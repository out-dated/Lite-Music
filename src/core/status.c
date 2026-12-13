#include "litemusic/status.h"

#include <stdarg.h>
#include <stdio.h>

const char *lm_status_str(lm_status status)
{
    switch (status) {
    case LM_OK: return "ok";
    case LM_ERR_INVALID_ARG: return "invalid argument";
    case LM_ERR_NOMEM: return "out of memory";
    case LM_ERR_PARSE: return "parse error";
    case LM_ERR_NETWORK: return "network error";
    case LM_ERR_HTTP: return "http error";
    case LM_ERR_NOT_FOUND: return "not found";
    case LM_ERR_TYPE: return "wrong json type";
    case LM_ERR_IO: return "io error";
    case LM_ERR_UNSUPPORTED: return "unsupported";
    case LM_ERR_STATE: return "invalid state";
    }
    return "unknown";
}

void lm_err_set(char err[LM_ERR_BUF], const char *fmt, ...)
{
    va_list ap;

    if (err == NULL) {
        return;
    }
    if (fmt == NULL) {
        err[0] = '\0';
        return;
    }
    va_start(ap, fmt);
    (void)vsnprintf(err, LM_ERR_BUF, fmt, ap);
    va_end(ap);
}
