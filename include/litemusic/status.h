/*
 * status.h - error codes shared by all Lite-Music modules.
 *
 * Every fallible function returns lm_status. Functions that can fail for
 * more than one reason also write a human-readable message into a caller
 * supplied buffer of at least LM_ERR_BUF bytes. Core modules never call
 * exit() and never abort on recoverable errors.
 */
#ifndef LITEMUSIC_STATUS_H
#define LITEMUSIC_STATUS_H

#define LM_ERR_BUF 256

typedef enum lm_status {
    LM_OK = 0,
    LM_ERR_INVALID_ARG,  /* bad pointer, empty string, out-of-range value */
    LM_ERR_NOMEM,        /* allocation failed */
    LM_ERR_PARSE,        /* JSON / text could not be parsed */
    LM_ERR_NETWORK,      /* connection, DNS, TLS or timeout failure */
    LM_ERR_HTTP,         /* HTTP response with status outside 200..299 */
    LM_ERR_NOT_FOUND,    /* requested value or path is absent */
    LM_ERR_TYPE,         /* JSON value has the wrong type */
    LM_ERR_IO,           /* file or disk access failed */
    LM_ERR_UNSUPPORTED,  /* not implemented in this build */
    LM_ERR_STATE         /* call is not valid in the current state */
} lm_status;

/* Static, human-readable name of a status. Never returns NULL. */
const char *lm_status_str(lm_status status);

/* Write a formatted message into err (size LM_ERR_BUF). err may be NULL. */
void lm_err_set(char err[LM_ERR_BUF], const char *fmt, ...);

#endif /* LITEMUSIC_STATUS_H */
