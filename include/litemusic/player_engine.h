/*
 * player_engine.h - audio backend interface.
 *
 * The controller and the UI only talk to this interface. The default
 * backend is libmpv (compile time option LITEMUSIC_ENABLE_MPV). An engine
 * implementation is wrapped by lm_player_engine_wrap(), which takes
 * ownership of impl and calls ops->destroy on lm_player_engine_free().
 *
 * Threading: the event listener is invoked from the backend's own thread.
 * It must only set flags or enqueue work; it must never call back into the
 * player controller or the engine.
 */
#ifndef LITEMUSIC_PLAYER_ENGINE_H
#define LITEMUSIC_PLAYER_ENGINE_H

#include <stdint.h>

#include "litemusic/status.h"

typedef enum lm_engine_event {
    LM_ENGINE_EVENT_ENDED = 0, /* track reached its natural end */
    LM_ENGINE_EVENT_ERROR      /* playback failed; message may be NULL */
} lm_engine_event;

typedef struct lm_engine_listener {
    void (*on_event)(void *userdata, lm_engine_event event, const char *message);
    void *userdata;
} lm_engine_listener;

typedef struct lm_player_engine lm_player_engine;

typedef struct lm_player_engine_ops {
    lm_status (*load)(void *impl, const char *url, int64_t start_ms,
                      char err[LM_ERR_BUF]);
    lm_status (*play)(void *impl, char err[LM_ERR_BUF]);
    lm_status (*pause)(void *impl, char err[LM_ERR_BUF]);
    lm_status (*seek)(void *impl, int64_t position_ms, char err[LM_ERR_BUF]);
    lm_status (*set_volume)(void *impl, int volume, char err[LM_ERR_BUF]);
    /* Fill both values in milliseconds. NULL out parameters are ignored. */
    lm_status (*get_time)(void *impl, int64_t *position_ms,
                          int64_t *duration_ms);
    /* Register a listener. listener may be NULL to unregister. */
    void (*set_listener)(void *impl, const lm_engine_listener *listener);
    /* Set an engine property by name, e.g. "af", "speed" or "volume".
     * An empty value resets the property. Optional: NULL means unsupported. */
    lm_status (*set_property)(void *impl, const char *name, const char *value,
                              char err[LM_ERR_BUF]);
    void (*destroy)(void *impl);
} lm_player_engine_ops;

struct lm_player_engine {
    const lm_player_engine_ops *ops;
    void *impl;
};

/* Wrap an implementation. Takes ownership of impl. */
lm_status lm_player_engine_wrap(lm_player_engine **out,
                                const lm_player_engine_ops *ops, void *impl,
                                char err[LM_ERR_BUF]);

/* Unregister the listener, call destroy(impl) and free the wrapper. */
void lm_player_engine_free(lm_player_engine *engine);

lm_status lm_player_engine_load(lm_player_engine *engine, const char *url,
                                int64_t start_ms, char err[LM_ERR_BUF]);
lm_status lm_player_engine_play(lm_player_engine *engine, char err[LM_ERR_BUF]);
lm_status lm_player_engine_pause(lm_player_engine *engine, char err[LM_ERR_BUF]);
lm_status lm_player_engine_seek(lm_player_engine *engine, int64_t position_ms,
                                char err[LM_ERR_BUF]);
lm_status lm_player_engine_set_volume(lm_player_engine *engine, int volume,
                                      char err[LM_ERR_BUF]);
void lm_player_engine_get_time(const lm_player_engine *engine,
                               int64_t *position_ms, int64_t *duration_ms);
void lm_player_engine_set_listener(lm_player_engine *engine,
                                   const lm_engine_listener *listener);

/* Set one backend property. Returns LM_ERR_UNSUPPORTED when the backend has
 * no property support. */
lm_status lm_player_engine_set_property(lm_player_engine *engine,
                                        const char *name, const char *value,
                                        char err[LM_ERR_BUF]);

/* Default libmpv backend. Returns LM_ERR_UNSUPPORTED when this build has no
 * libmpv. It sets --no-video, --idle and reports ENDED events on its own
 * event thread. */
lm_status lm_player_engine_mpv_create(lm_player_engine **out,
                                      const lm_engine_listener *listener,
                                      char err[LM_ERR_BUF]);

#endif /* LITEMUSIC_PLAYER_ENGINE_H */
