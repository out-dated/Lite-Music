/*
 * util.h - small string helpers with explicit ownership.
 *
 * All strings returned by lm_str_dup() are heap allocated. The caller owns
 * them and must release them with free().
 */
#ifndef LITEMUSIC_UTIL_H
#define LITEMUSIC_UTIL_H

#include <stddef.h>

/* Duplicate src. Returns NULL when src is NULL. On allocation failure
 * returns NULL as well; callers that must tell the cases apart check src. */
char *lm_str_dup(const char *src);

/* Free *dst, then store a duplicate of src in it. Safe with *dst == NULL.
 * Returns LM_OK, or LM_ERR_NOMEM when src is non-NULL and the copy fails
 * (in that case *dst is left NULL). */
int lm_str_replace(char **dst, const char *src);

#endif /* LITEMUSIC_UTIL_H */
