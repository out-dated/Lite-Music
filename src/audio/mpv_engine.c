#include "litemusic/player_engine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef LITEMUSIC_HAVE_MPV
#define LITEMUSIC_HAVE_MPV 0
#endif

#if LITEMUSIC_HAVE_MPV

#include <pthread.h>
#include <stdatomic.h>

#include <mpv/client.h>

typedef struct mpv_impl {
    mpv_handle *mpv;
    pthread_t thread;
    atomic_int quit;
    pthread_mutex_t listener_lock;
    lm_engine_listener listener;
} mpv_impl;

static void mpv_dispatch(mpv_impl *impl, lm_engine_event event,
                         const char *message)
{
    lm_engine_listener listener;

    pthread_mutex_lock(&impl->listener_lock);
    listener = impl->listener;
    pthread_mutex_unlock(&impl->listener_lock);
    if (listener.on_event != NULL) {
        listener.on_event(listener.userdata, event, message);
    }
}

static void *mpv_event_thread(void *arg)
{
    mpv_impl *impl = arg;

    for (;;) {
        mpv_event *event = mpv_wait_event(impl->mpv, 1.0);
        if (atomic_load(&impl->quit)) {
            break;
        }
        if (event == NULL) {
            continue;
        }
        switch (event->event_id) {
        case MPV_EVENT_END_FILE: {
            mpv_event_end_file *end = event->data;
            if (end->reason == MPV_END_FILE_REASON_EOF) {
                mpv_dispatch(impl, LM_ENGINE_EVENT_ENDED, NULL);
            } else if (end->reason == MPV_END_FILE_REASON_ERROR) {
                mpv_dispatch(impl, LM_ENGINE_EVENT_ERROR,
                             mpv_error_string(end->error));
            }
            break;
        }
        case MPV_EVENT_SHUTDOWN:
            return NULL;
        default:
            break;
        }
    }
    return NULL;
}

static lm_status mpv_load(void *opaque, const char *url, int64_t start_ms,
                          char err[LM_ERR_BUF])
{
    mpv_impl *impl = opaque;
    const char *args[] = {"loadfile", url, "replace", NULL};
    int code;

    /* Always load paused. The caller resumes with play() when it wants sound.
     * This stops the first few audio frames from leaking out before a restored
     * song is moved to its saved spot and paused. */
    code = mpv_set_property_string(impl->mpv, "pause", "yes");
    if (code < 0) {
        lm_err_set(err, "mpv pause-before-load failed: %s",
                   mpv_error_string(code));
        return LM_ERR_STATE;
    }
    code = mpv_command(impl->mpv, args);
    if (code < 0) {
        lm_err_set(err, "mpv loadfile failed: %s", mpv_error_string(code));
        return LM_ERR_STATE;
    }
    if (start_ms > 0) {
        char seconds[64];
        const char *seek_args[] = {"seek", seconds, "absolute+exact", NULL};
        (void)snprintf(seconds, sizeof(seconds), "%.3f",
                       (double)start_ms / 1000.0);
        code = mpv_command(impl->mpv, seek_args);
        if (code < 0) {
            lm_err_set(err, "mpv seek failed: %s", mpv_error_string(code));
            return LM_ERR_STATE;
        }
    }
    return LM_OK;
}

static lm_status mpv_play(void *opaque, char err[LM_ERR_BUF])
{
    mpv_impl *impl = opaque;
    int code = mpv_set_property_string(impl->mpv, "pause", "no");

    if (code < 0) {
        lm_err_set(err, "mpv play failed: %s", mpv_error_string(code));
        return LM_ERR_STATE;
    }
    return LM_OK;
}

static lm_status mpv_pause(void *opaque, char err[LM_ERR_BUF])
{
    mpv_impl *impl = opaque;
    int code = mpv_set_property_string(impl->mpv, "pause", "yes");

    if (code < 0) {
        lm_err_set(err, "mpv pause failed: %s", mpv_error_string(code));
        return LM_ERR_STATE;
    }
    return LM_OK;
}

static lm_status mpv_seek(void *opaque, int64_t position_ms,
                          char err[LM_ERR_BUF])
{
    mpv_impl *impl = opaque;
    char seconds[64];
    const char *args[] = {"seek", seconds, "absolute+exact", NULL};
    int code;

    (void)snprintf(seconds, sizeof(seconds), "%.3f", (double)position_ms / 1000.0);
    code = mpv_command(impl->mpv, args);
    if (code < 0) {
        lm_err_set(err, "mpv seek failed: %s", mpv_error_string(code));
        return LM_ERR_STATE;
    }
    return LM_OK;
}

static lm_status mpv_set_volume(void *opaque, int volume, char err[LM_ERR_BUF])
{
    mpv_impl *impl = opaque;
    double value = (double)volume;
    int code = mpv_set_property(impl->mpv, "volume", MPV_FORMAT_DOUBLE, &value);

    if (code < 0) {
        lm_err_set(err, "mpv volume failed: %s", mpv_error_string(code));
        return LM_ERR_STATE;
    }
    return LM_OK;
}

static lm_status mpv_set_prop(void *opaque, const char *name,
                              const char *value, char err[LM_ERR_BUF])
{
    mpv_impl *impl = opaque;
    int code = mpv_set_property_string(impl->mpv, name, value);

    if (code < 0) {
        lm_err_set(err, "mpv set %s failed: %s", name, mpv_error_string(code));
        return LM_ERR_STATE;
    }
    return LM_OK;
}

static lm_status mpv_get_time(void *opaque, int64_t *position_ms,
                              int64_t *duration_ms)
{
    mpv_impl *impl = opaque;
    double position = 0.0;
    double duration = 0.0;

    if (position_ms != NULL) {
        (void)mpv_get_property(impl->mpv, "time-pos", MPV_FORMAT_DOUBLE,
                               &position);
        *position_ms = (int64_t)(position * 1000.0);
    }
    if (duration_ms != NULL) {
        (void)mpv_get_property(impl->mpv, "duration", MPV_FORMAT_DOUBLE,
                               &duration);
        *duration_ms = (int64_t)(duration * 1000.0);
    }
    return LM_OK;
}

static void mpv_set_listener(void *opaque, const lm_engine_listener *listener)
{
    mpv_impl *impl = opaque;

    pthread_mutex_lock(&impl->listener_lock);
    if (listener != NULL) {
        impl->listener = *listener;
    } else {
        memset(&impl->listener, 0, sizeof(impl->listener));
    }
    pthread_mutex_unlock(&impl->listener_lock);
}

static void mpv_impl_destroy(void *opaque)
{
    mpv_impl *impl = opaque;

    if (impl == NULL) {
        return;
    }
    if (impl->mpv != NULL) {
        atomic_store(&impl->quit, 1);
        mpv_wakeup(impl->mpv);
        (void)pthread_join(impl->thread, NULL);
        mpv_terminate_destroy(impl->mpv);
    }
    pthread_mutex_destroy(&impl->listener_lock);
    free(impl);
}

static const lm_player_engine_ops mpv_ops = {
    mpv_load,     mpv_play,     mpv_pause,
    mpv_seek,     mpv_set_volume, mpv_get_time,
    mpv_set_listener, mpv_set_prop, mpv_impl_destroy
};

lm_status lm_player_engine_mpv_create(lm_player_engine **out,
                                      const lm_engine_listener *listener,
                                      char err[LM_ERR_BUF])
{
    mpv_impl *impl;
    const char *options[][2] = {
        {"vid", "no"},           {"audio-display", "no"},
        {"idle", "yes"},         {"terminal", "no"},
        {"input-default-bindings", "no"}, {"osc", "no"},
        {"ytdl", "no"},          {"config", "no"},
        /* Start on the first audio packet, then keep a deep read-ahead so a
         * slow network never stalls the song mid-phrase. */
        {"cache", "yes"},
        /* Start on the first packets, but pause and refill if the network
         * ever runs dry, instead of playing broken, choppy audio. */
        {"cache-pause", "yes"},
        {"cache-pause-initial", "no"},
        {"cache-pause-wait", "1"},
        {"cache-secs", "120"},
        {"demuxer-readahead-secs", "20"},
        {"demuxer-max-bytes", "64MiB"},
        {"demuxer-max-back-bytes", "8MiB"},
        /* One second of decoded audio rides out CPU spikes when other apps
         * are busy, so the sound does not crackle or drop. */
        {"audio-buffer", "1.0"},
        {"cache-on-disk", "no"},
        {"audio-exclusive", "no"},
        {"audio-stream-silence", "yes"},
        {"network-timeout", "20"},
    };
    size_t i;
    int code;
    lm_status status;

    if (out == NULL) {
        lm_err_set(err, "mpv: out is NULL");
        return LM_ERR_INVALID_ARG;
    }
    *out = NULL;
    impl = calloc(1, sizeof(*impl));
    if (impl == NULL) {
        lm_err_set(err, "mpv: out of memory");
        return LM_ERR_NOMEM;
    }
    atomic_init(&impl->quit, 0);
    if (pthread_mutex_init(&impl->listener_lock, NULL) != 0) {
        free(impl);
        lm_err_set(err, "mpv: cannot init listener lock");
        return LM_ERR_NOMEM;
    }
    if (listener != NULL) {
        impl->listener = *listener;
    }
    impl->mpv = mpv_create();
    if (impl->mpv == NULL) {
        pthread_mutex_destroy(&impl->listener_lock);
        free(impl);
        lm_err_set(err, "mpv: mpv_create failed");
        return LM_ERR_NOMEM;
    }
    for (i = 0; i < sizeof(options) / sizeof(options[0]); i++) {
        (void)mpv_set_option_string(impl->mpv, options[i][0], options[i][1]);
    }
    code = mpv_initialize(impl->mpv);
    if (code < 0) {
        lm_err_set(err, "mpv: initialise failed: %s", mpv_error_string(code));
        mpv_terminate_destroy(impl->mpv);
        pthread_mutex_destroy(&impl->listener_lock);
        free(impl);
        return LM_ERR_STATE;
    }
    if (pthread_create(&impl->thread, NULL, mpv_event_thread, impl) != 0) {
        lm_err_set(err, "mpv: cannot start the event thread");
        mpv_terminate_destroy(impl->mpv);
        pthread_mutex_destroy(&impl->listener_lock);
        free(impl);
        return LM_ERR_NOMEM;
    }
    status = lm_player_engine_wrap(out, &mpv_ops, impl, err);
    if (status != LM_OK) {
        mpv_impl_destroy(impl);
    }
    return status;
}

#else /* no libmpv in this build */

lm_status lm_player_engine_mpv_create(lm_player_engine **out,
                                      const lm_engine_listener *listener,
                                      char err[LM_ERR_BUF])
{
    (void)listener;
    if (out != NULL) {
        *out = NULL;
    }
    lm_err_set(err, "libmpv is not available in this build; install mpv or "
                    "configure with -DLITEMUSIC_ENABLE_MPV=ON");
    return LM_ERR_UNSUPPORTED;
}

#endif /* LITEMUSIC_HAVE_MPV */
