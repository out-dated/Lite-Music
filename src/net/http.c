#include "litemusic/http.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <curl/curl.h>

#define LM_HTTP_DEFAULT_TIMEOUT_MS 15000L
#define LM_HTTP_DEFAULT_MAX_BODY (4u * 1024u * 1024u)
#define LM_HTTP_MAX_REDIRECTS 5L
#define LM_HTTP_CONNECT_TIMEOUT_MS 10000L

struct lm_http {
    CURL *easy;
    long timeout_ms;
    size_t max_body_bytes;
};

typedef struct lm_body {
    char *data;
    size_t len;
    size_t cap;
    size_t limit;
    int overflow;
} lm_body;

static pthread_once_t g_curl_once = PTHREAD_ONCE_INIT;
static CURLcode g_curl_global_code = CURLE_OK;

static void lm_curl_global_init_once(void)
{
    g_curl_global_code = curl_global_init(CURL_GLOBAL_DEFAULT);
}

static CURLcode lm_curl_ensure_global(void)
{
    (void)pthread_once(&g_curl_once, lm_curl_global_init_once);
    return g_curl_global_code;
}

static int lm_body_append(lm_body *body, const char *data, size_t len)
{
    size_t needed;
    size_t cap;
    char *grown;

    if (body->overflow) {
        return 0;
    }
    if (len > body->limit - body->len) {
        body->overflow = 1;
        return 0;
    }
    needed = body->len + len + 1; /* keep room for the NUL terminator */
    if (needed > body->cap) {
        cap = body->cap == 0 ? 4096 : body->cap;
        while (cap < needed) {
            if (cap > (size_t)-1 / 2) {
                body->overflow = 1;
                return 0;
            }
            cap *= 2;
        }
        grown = realloc(body->data, cap);
        if (grown == NULL) {
            body->overflow = 1;
            return 0;
        }
        body->data = grown;
        body->cap = cap;
    }
    memcpy(body->data + body->len, data, len);
    body->len += len;
    body->data[body->len] = '\0';
    return len;
}

static size_t lm_http_write_cb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    lm_body *body = userdata;
    size_t bytes = size * nmemb;

    if (size != 0 && bytes / size != nmemb) {
        return 0;
    }
    return (size_t)lm_body_append(body, ptr, bytes);
}

static struct curl_slist *lm_build_headers(const char *const *headers)
{
    struct curl_slist *list = NULL;
    struct curl_slist *appended;
    size_t i;

    if (headers == NULL) {
        return NULL;
    }
    for (i = 0; headers[i] != NULL; i++) {
        appended = curl_slist_append(list, headers[i]);
        if (appended == NULL) {
            curl_slist_free_all(list);
            return NULL;
        }
        list = appended;
    }
    return list;
}

lm_status lm_http_open(lm_http **out, long timeout_ms, size_t max_body_bytes,
                       char err[LM_ERR_BUF])
{
    lm_http *http;
    CURLcode code;
    CURL *easy;

    if (out == NULL) {
        lm_err_set(err, "http: out is NULL");
        return LM_ERR_INVALID_ARG;
    }
    *out = NULL;

    code = lm_curl_ensure_global();
    if (code != CURLE_OK) {
        lm_err_set(err, "http: curl_global_init failed: %s",
                   curl_easy_strerror(code));
        return LM_ERR_NETWORK;
    }
    easy = curl_easy_init();
    if (easy == NULL) {
        lm_err_set(err, "http: curl_easy_init failed");
        return LM_ERR_NOMEM;
    }
    http = calloc(1, sizeof(*http));
    if (http == NULL) {
        curl_easy_cleanup(easy);
        lm_err_set(err, "http: out of memory");
        return LM_ERR_NOMEM;
    }
    http->easy = easy;
    http->timeout_ms = timeout_ms > 0 ? timeout_ms : LM_HTTP_DEFAULT_TIMEOUT_MS;
    http->max_body_bytes = max_body_bytes > 0 ? max_body_bytes
                                              : LM_HTTP_DEFAULT_MAX_BODY;

    if (curl_easy_setopt(easy, CURLOPT_COOKIEFILE, "") != CURLE_OK) {
        lm_http_close(http);
        lm_err_set(err, "http: cannot enable the cookie engine");
        return LM_ERR_NETWORK;
    }
    *out = http;
    return LM_OK;
}

void lm_http_close(lm_http *http)
{
    if (http == NULL) {
        return;
    }
    curl_easy_cleanup(http->easy);
    free(http);
}

void lm_http_response_init(lm_http_response *response)
{
    if (response == NULL) {
        return;
    }
    memset(response, 0, sizeof(*response));
}

void lm_http_response_free(lm_http_response *response)
{
    if (response == NULL) {
        return;
    }
    free(response->body);
    memset(response, 0, sizeof(*response));
}

lm_status lm_http_perform(lm_http *http, const lm_http_request *request,
                          lm_http_response *response, char err[LM_ERR_BUF])
{
    CURL *easy;
    CURLcode code;
    struct curl_slist *headers = NULL;
    lm_body body;
    char curl_error[CURL_ERROR_SIZE];
    long timeout_ms;
    long status = 0;
    lm_status result = LM_OK;

    if (response == NULL) {
        lm_err_set(err, "http: response is NULL");
        return LM_ERR_INVALID_ARG;
    }
    lm_http_response_init(response);
    if (http == NULL || request == NULL || request->url == NULL) {
        lm_err_set(err, "http: http or url is NULL");
        return LM_ERR_INVALID_ARG;
    }
    if (strncmp(request->url, "http://", 7) != 0 &&
        strncmp(request->url, "https://", 8) != 0) {
        lm_err_set(err, "http: unsupported url scheme");
        return LM_ERR_INVALID_ARG;
    }

    easy = http->easy;
    memset(&body, 0, sizeof(body));
    body.limit = http->max_body_bytes;
    curl_error[0] = '\0';

    curl_easy_reset(easy); /* keeps connection cache, DNS cache and cookies */
    headers = lm_build_headers(request->headers);
    if (request->headers != NULL && headers == NULL) {
        lm_err_set(err, "http: cannot build request headers");
        return LM_ERR_NOMEM;
    }

    timeout_ms = request->timeout_ms > 0 ? request->timeout_ms : http->timeout_ms;

    (void)curl_easy_setopt(easy, CURLOPT_URL, request->url);
    (void)curl_easy_setopt(easy, CURLOPT_NOSIGNAL, 1L);
    (void)curl_easy_setopt(easy, CURLOPT_FOLLOWLOCATION, 1L);
    (void)curl_easy_setopt(easy, CURLOPT_MAXREDIRS, LM_HTTP_MAX_REDIRECTS);
    (void)curl_easy_setopt(easy, CURLOPT_CONNECTTIMEOUT_MS, LM_HTTP_CONNECT_TIMEOUT_MS);
    (void)curl_easy_setopt(easy, CURLOPT_TIMEOUT_MS, timeout_ms);
    (void)curl_easy_setopt(easy, CURLOPT_ACCEPT_ENCODING, "");
    (void)curl_easy_setopt(easy, CURLOPT_PROTOCOLS_STR, "http,https");
    (void)curl_easy_setopt(easy, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
    (void)curl_easy_setopt(easy, CURLOPT_ERRORBUFFER, curl_error);
    (void)curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, lm_http_write_cb);
    (void)curl_easy_setopt(easy, CURLOPT_WRITEDATA, &body);
    (void)curl_easy_setopt(easy, CURLOPT_HTTPHEADER, headers);

    if (request->body != NULL) {
        (void)curl_easy_setopt(easy, CURLOPT_POST, 1L);
        (void)curl_easy_setopt(easy, CURLOPT_POSTFIELDS, request->body);
        (void)curl_easy_setopt(easy, CURLOPT_POSTFIELDSIZE_LARGE,
                               (curl_off_t)request->body_len);
    }

    code = curl_easy_perform(easy);
    (void)curl_easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &status);
    curl_slist_free_all(headers);

    if (code != CURLE_OK) {
        if (body.overflow) {
            lm_err_set(err, "http: response larger than %zu bytes",
                       http->max_body_bytes);
            result = LM_ERR_NETWORK;
        } else {
            lm_err_set(err, "http: %s",
                       curl_error[0] != '\0' ? curl_error
                                             : curl_easy_strerror(code));
            result = LM_ERR_NETWORK;
        }
    } else if (body.overflow) {
        lm_err_set(err, "http: response larger than %zu bytes",
                   http->max_body_bytes);
        result = LM_ERR_NETWORK;
    } else {
        response->status = status;
        response->body = body.data;
        response->len = body.len;
        body.data = NULL;
        if (status < 200 || status > 299) {
            lm_err_set(err, "http: request failed with status %ld", status);
            result = LM_ERR_HTTP;
        }
    }
    free(body.data);
    if (result != LM_OK) {
        (void)snprintf(response->err, sizeof(response->err), "%s", err ? err : "");
    }
    return result;
}

lm_status lm_http_get(lm_http *http, const char *url,
                      const char *const *headers,
                      lm_http_response *response, char err[LM_ERR_BUF])
{
    lm_http_request request;

    memset(&request, 0, sizeof(request));
    request.url = url;
    request.headers = headers;
    return lm_http_perform(http, &request, response, err);
}

lm_status lm_http_post_json(lm_http *http, const char *url,
                            const char *body, size_t body_len,
                            const char *const *headers,
                            lm_http_response *response, char err[LM_ERR_BUF])
{
    lm_http_request request;

    memset(&request, 0, sizeof(request));
    request.url = url;
    request.body = body;
    request.body_len = body_len;
    request.headers = headers;
    return lm_http_perform(http, &request, response, err);
}
