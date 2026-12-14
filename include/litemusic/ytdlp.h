/*
 * ytdlp.h - extract direct audio stream URLs using the external yt-dlp program.
 *
 * This module uses yt-dlp as a URL resolver ONLY. It never downloads audio files.
 * yt-dlp runs as a child process to extract the direct streaming URL, which is
 * then passed to libmpv for live network streaming.
 *
 * Authentication:
 *   - Supports Netscape-format cookies.txt for authenticated requests
 *   - Cookie file path is configurable
 *   - Cookie contents are never logged
 *
 * The tool is looked up in this order:
 *   1. the LITEMUSIC_YTDLP environment variable,
 *   2. "yt-dlp" in PATH,
 *   3. $HOME/.local/bin/yt-dlp.
 */
#ifndef LITEMUSIC_YTDLP_H
#define LITEMUSIC_YTDLP_H

#include <stddef.h>

#include "litemusic/status.h"

/* Why a resolve failed. Drives the fallback chain and the UI message. */
typedef enum {
    LM_YTDLP_ERR_NONE = 0,      /* not an error */
    LM_YTDLP_ERR_LOGIN,         /* "Sign in to confirm you're not a bot" */
    LM_YTDLP_ERR_AGE,           /* age-restricted; needs cookies */
    LM_YTDLP_ERR_MISSING,       /* video gone / private */
    LM_YTDLP_ERR_TRANSIENT      /* network, format, anything else */
} lm_ytdlp_error_kind;

/* Classify a yt-dlp error message. Never returns LM_YTDLP_ERR_NONE for a
 * non-empty string that came from a failed run. */
lm_ytdlp_error_kind lm_ytdlp_error_kind_of(const char *message);

/* 1 when a yt-dlp program was found, 0 otherwise. */
int lm_ytdlp_available(void);

/* Extract the direct audio stream URL for video_id using yt-dlp.
 * Does NOT download any audio content. Returns the URL in out_url (new string).
 * cookies_path: optional path to Netscape-format cookies.txt (NULL for none).
 * The returned URL is a direct audio stream URL suitable for libmpv streaming. */
lm_status lm_ytdlp_extract_url(const char *video_id, const char *cookies_path,
                               char **out_url, char err[LM_ERR_BUF]);

/* Backward compatibility: now extracts URL instead of downloading.
 * The caller must stream the URL directly via libmpv. */
lm_status lm_ytdlp_download(const char *video_id, const char *cache_dir,
                            char **out_path, char err[LM_ERR_BUF]);

/* Download the audio of video_id into dir. The file keeps yt-dlp's native
 * audio container (m4a or webm). The final path is returned in out_path.
 * cookies_path may be NULL. */
lm_status lm_ytdlp_download_audio(const char *video_id, const char *dir,
                                  const char *cookies_path, char **out_path,
                                  char err[LM_ERR_BUF]);

/* For API compatibility - extracts fresh URL each time. */
lm_status lm_ytdlp_cached_path(const char *video_id, const char *cache_dir,
                               char **out_path);

#endif /* LITEMUSIC_YTDLP_H */