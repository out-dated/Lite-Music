/*
 * http.h - thin libcurl wrapper.
 *
 * Ownership:
 *  - lm_http is an opaque session. It owns one easy handle and a cookie
 *    store; serialise access to one session or use one session per thread.
 *  - lm_http_response owns its body buffer (malloc, may be NULL when len is
 *    0). Release it with lm_http_response_free().
 *  - Request strings (url, body, headers) are borrowed for the call only.
 *
 * All functions return lm_status. On failure err (size LM_ERR_BUF) holds a
 * short message; it is also copied into response->err for convenience.
 */
#ifndef LITEMUSIC_HTTP_H
#define LITEMUSIC_HTTP_H

#include <stddef.h>
#include "litemusic/status.h"

typedef struct lm_http lm_http;

typedef struct lm_http_request {
    const char *url;                /* required, http:// or https:// */
    const char *body;               /* optional request body */
    size_t body_len;                /* bytes in body (ignored when NULL) */
    const char *const *headers;     /* optional NULL-terminated list */
    long timeout_ms;                /* <= 0 uses the session default */
} lm_http_request;

typedef struct lm_http_response {
    long status;   /* HTTP status code, 0 on transport failure */
    char *body;    /* owned, NUL terminated, may be NULL */
    size_t len;    /* body length in bytes (without the NUL) */
    char err[LM_ERR_BUF]; /* empty on success */
} lm_http_response;

/* Create a session. timeout_ms <= 0 means 15000. max_body_bytes == 0 means
 * 4 MiB. The global curl state is reference counted internally. */
lm_status lm_http_open(lm_http **out, long timeout_ms, size_t max_body_bytes,
                       char err[LM_ERR_BUF]);
void lm_http_close(lm_http *http);

void lm_http_response_init(lm_http_response *response);
void lm_http_response_free(lm_http_response *response);

/* Perform one request. 2xx is success; other HTTP codes return
 * LM_ERR_HTTP but still leave the body readable for diagnostics. */
lm_status lm_http_perform(lm_http *http, const lm_http_request *request,
                          lm_http_response *response, char err[LM_ERR_BUF]);

/* Helpers built on lm_http_perform(). */
lm_status lm_http_get(lm_http *http, const char *url,
                      const char *const *headers,
                      lm_http_response *response, char err[LM_ERR_BUF]);

lm_status lm_http_post_json(lm_http *http, const char *url,
                            const char *body, size_t body_len,
                            const char *const *headers,
                            lm_http_response *response, char err[LM_ERR_BUF]);

#endif /* LITEMUSIC_HTTP_H */
