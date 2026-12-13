/*
 * litemusic-cli - headless check tool for the InnerTube layer.
 *
 * Usage:
 *   litemusic-cli search <query> [params]
 *   litemusic-cli album <browseId>
 *   litemusic-cli queue <videoId> [playlistId]
 *   litemusic-cli stream <videoId>
 *
 * With no playlistId the queue command uses "RD<videoId>", which makes
 * InnerTube return the automix radio queue. The stream command resolves an
 * audio URL through /player but does not play it.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "litemusic/innertube.h"
#include "litemusic/queue.h"
#include "litemusic/stream_resolver.h"
#include "litemusic/track.h"

static void print_track(size_t index, const lm_track *track)
{
    long long duration = (long long)(track->duration_ms / 1000);
    (void)printf("%2zu | %-11s | %s | %s | %s | %02lld:%02lld\n", index,
                 track->video_id != NULL ? track->video_id : "-",
                 track->title != NULL ? track->title : "(no title)",
                 track->artists != NULL ? track->artists : "(no artist)",
                 track->album != NULL ? track->album : "-",
                 duration / 60, duration % 60);
}

static void print_queue(const lm_queue *queue)
{
    size_t i;

    if (queue->count == 0) {
        (void)printf("no tracks\n");
        return;
    }
    for (i = 0; i < queue->count; i++) {
        print_track(i + 1, &queue->items[i]);
    }
}

static int fail(const char *what, const char *err)
{
    (void)fprintf(stderr, "%s: %s\n", what, err != NULL ? err : "unknown error");
    return 1;
}

/* Resolve one audio stream and print its details. No audio is played. */
static int run_stream(const char *video_id)
{
    lm_innertube_config cfg;
    lm_stream_resolver *resolver = NULL;
    lm_track track;
    lm_stream stream;
    char err[LM_ERR_BUF];
    int exit_code = 0;

    err[0] = '\0';
    if (lm_innertube_config_init_vr(&cfg) != LM_OK) {
        return fail("config", "out of memory");
    }
    if (lm_stream_resolver_innertube_open(&resolver, &cfg, err) != LM_OK) {
        lm_innertube_config_free(&cfg);
        return fail("resolver", err);
    }
    lm_innertube_config_free(&cfg);

    lm_track_init(&track);
    lm_stream_init(&stream);
    (void)lm_track_set_video_id(&track, video_id);
    if (lm_stream_resolver_resolve(resolver, &track, &stream, err) != LM_OK) {
        exit_code = fail("stream", err);
    } else {
        (void)printf("mime: %s\nitag: %d\nbitrate: %d\nexpires_at_ms: %lld\nurl: %s\n",
                     stream.mime_type != NULL ? stream.mime_type : "-",
                     stream.itag, stream.bitrate,
                     (long long)stream.expires_at_unix_ms,
                     stream.url != NULL ? stream.url : "-");
    }
    lm_stream_free(&stream);
    lm_track_free(&track);
    lm_stream_resolver_close(resolver);
    return exit_code;
}

int main(int argc, char **argv)
{
    lm_innertube_config cfg;
    lm_innertube *client = NULL;
    lm_queue queue;
    char err[LM_ERR_BUF];
    int exit_code = 0;

    if (argc < 3) {
        (void)fprintf(stderr,
                      "usage:\n"
                      "  litemusic-cli search <query> [params]\n"
                      "  litemusic-cli album <browseId>\n"
                      "  litemusic-cli queue <videoId> [playlistId]\n"
                      "  litemusic-cli stream <videoId>\n");
        return 2;
    }
    if (strcmp(argv[1], "stream") == 0) {
        return run_stream(argv[2]);
    }
    err[0] = '\0';
    if (lm_innertube_config_init(&cfg) != LM_OK) {
        return fail("config", "out of memory");
    }
    if (lm_innertube_open(&client, &cfg, err) != LM_OK) {
        lm_innertube_config_free(&cfg);
        return fail("open", err);
    }
    lm_innertube_config_free(&cfg); /* the client keeps its own copy */
    lm_queue_init(&queue);

    if (strcmp(argv[1], "search") == 0) {
        char *continuation = NULL;
        if (lm_innertube_search(client, argv[2],
                                argc > 3 ? argv[3] : NULL, &queue,
                                &continuation, err) != LM_OK) {
            exit_code = fail("search", err);
        } else {
            print_queue(&queue);
            if (continuation != NULL) {
                (void)printf("continuation: %s\n", continuation);
            }
        }
        free(continuation);
    } else if (strcmp(argv[1], "album") == 0) {
        lm_browse_info info;
        lm_browse_info_init(&info);
        if (lm_innertube_browse(client, argv[2], &info, err) != LM_OK) {
            exit_code = fail("album", err);
        } else {
            (void)printf("%s\n%s\n\n",
                         info.title != NULL ? info.title : "(no title)",
                         info.subtitle != NULL ? info.subtitle : "");
            print_queue(&info.tracks);
        }
        lm_browse_info_free(&info);
    } else if (strcmp(argv[1], "queue") == 0) {
        char rd_playlist[64];
        const char *playlist_id = argc > 3 ? argv[3] : NULL;

        if (playlist_id == NULL) {
            /* The radio id expands to the automix queue for this video. */
            (void)snprintf(rd_playlist, sizeof(rd_playlist), "RD%s", argv[2]);
            playlist_id = rd_playlist;
        }
        if (lm_innertube_watch_queue(client, argv[2], playlist_id, &queue,
                                     err) != LM_OK) {
            exit_code = fail("queue", err);
        } else {
            print_queue(&queue);
        }
    } else {
        (void)fprintf(stderr, "unknown command: %s\n", argv[1]);
        exit_code = 2;
    }

    lm_queue_free(&queue);
    lm_innertube_close(client);
    return exit_code;
}
