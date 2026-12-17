/*
 * stream_resolver.h - abstract stream URL resolver interface.
 *
 * The resolver turns a track (video ID) into a direct audio stream URL
 * suitable for libmpv. The implementation may use InnerTube player API
 * or fall back to yt-dlp for URL extraction.
 *
 * Key design: yt-dlp is used ONLY for URL extraction, never for downloading.
 * libmpv streams directly from the returned URL.
 */
#ifndef LITEMUSIC_STREAM_RESOLVER_H
#define LITEMUSIC_STREAM_RESOLVER_H

#include <stdint.h>

#include "litemusic/status.h"
#include "litemusic/track.h"
#include "litemusic/innertube_config.h"

#define LM_ERR_BUF 256

typedef struct lm_stream {
    char *url;                    /* direct audio stream URL */
    char *mime_type;              /* e.g. "audio/mp4", "audio/webm" */
    int64_t expires_at_unix_ms;   /* when the URL expires (0 = unknown) */
    int itag;                     /* format itag from YouTube */
    int bitrate;                  /* bitrate in kbps */
    int from_cache;               /* 1 when the URL came from the URL cache */
} lm_stream;

void lm_stream_init(lm_stream *stream);
void lm_stream_free(lm_stream *stream);
lm_status lm_stream_copy(lm_stream *dst, const lm_stream *src);

/* Parse player response JSON into a stream (used by both InnerTube and tests) */
lm_status lm_stream_parse_player(const char *json_text, size_t len,
                                 lm_stream *out, char err[LM_ERR_BUF]);

/* Forward declaration */
typedef struct lm_stream_resolver_ops lm_stream_resolver_ops;

typedef struct lm_stream_resolver {
    const lm_stream_resolver_ops *ops;
    void *impl;
} lm_stream_resolver;

typedef struct lm_stream_resolver_ops {
    lm_status (*resolve)(void *impl, const lm_track *track,
                         lm_stream *out, char err[LM_ERR_BUF]);
    void (*destroy)(void *impl);
    /* Optional: drop the cached URL and resolve a fresh one. NULL means
     * the same as resolve. */
    lm_status (*refresh)(void *impl, const lm_track *track, lm_stream *out,
                         char err[LM_ERR_BUF]);
    /* Optional: skip InnerTube and resolve a fresh URL with yt-dlp only.
     * Used when a fresh InnerTube URL will not load in the player. */
    lm_status (*refresh_fallback)(void *impl, const lm_track *track,
                                  lm_stream *out, char err[LM_ERR_BUF]);
} lm_stream_resolver_ops;

/* Open resolver using InnerTube player API with optional yt-dlp fallback.
 * cookies_path: optional path to Netscape-format cookies.txt for yt-dlp. */
lm_status lm_stream_resolver_open(lm_stream_resolver **out,
                                  const lm_innertube_config *cfg,
                                  const char *cookies_path,
                                  char err[LM_ERR_BUF]);

/* Legacy API (uses default client config) */
lm_status lm_stream_resolver_innertube_open(lm_stream_resolver **out,
                                            const lm_innertube_config *cfg,
                                            char err[LM_ERR_BUF]);

/* Resolve a track to a direct audio stream URL.
 * The returned URL in out->url is a direct streaming URL for libmpv.
 * Never downloads audio files. */
lm_status lm_stream_resolver_resolve(lm_stream_resolver *resolver,
                                     const lm_track *track, lm_stream *out,
                                     char err[LM_ERR_BUF]);

/* Force refresh of the stream URL (e.g. when the current URL expires).
 * Clears any cached URL and re-resolves. */
lm_status lm_stream_resolver_refresh(lm_stream_resolver *resolver,
                                     const lm_track *track,
                                     lm_stream *out, char err[LM_ERR_BUF]);

/* Force refresh of the stream URL with yt-dlp only, skipping InnerTube. */
lm_status lm_stream_resolver_refresh_fallback(lm_stream_resolver *resolver,
                                              const lm_track *track,
                                              lm_stream *out,
                                              char err[LM_ERR_BUF]);

/* Resolve a track in the background and cache the URL, so the next play
 * command for it does not wait on InnerTube or yt-dlp. */
lm_status lm_stream_resolver_prefetch(lm_stream_resolver *resolver,
                                      const lm_track *track);

/* Store an already resolved URL, so a later resolve is instant. */
lm_status lm_stream_resolver_seed(lm_stream_resolver *resolver,
                                  const char *video_id, const char *url,
                                  int64_t expires_at_unix_ms);

/* 1 when a valid URL for video_id is already cached. */
int lm_stream_resolver_is_cached(lm_stream_resolver *resolver,
                                 const char *video_id);

void lm_stream_resolver_close(lm_stream_resolver *resolver);

#endif /* LITEMUSIC_STREAM_RESOLVER_H */