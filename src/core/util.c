#include "litemusic/util.h"

#include <stdlib.h>
#include <string.h>

char *lm_str_dup(const char *src)
{
    size_t len;
    char *copy;

    if (src == NULL) {
        return NULL;
    }
    len = strlen(src);
    copy = malloc(len + 1);
    if (copy == NULL) {
        return NULL;
    }
    memcpy(copy, src, len + 1);
    return copy;
}

int lm_str_replace(char **dst, const char *src)
{
    char *copy = NULL;

    if (dst == NULL) {
        return -1;
    }
    if (src != NULL) {
        copy = lm_str_dup(src);
        if (copy == NULL) {
            return -1;
        }
    }
    free(*dst);
    *dst = copy;
    return 0;
}
