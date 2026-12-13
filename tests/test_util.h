#ifndef LITEMUSIC_TEST_UTIL_H
#define LITEMUSIC_TEST_UTIL_H

#include <stdio.h>
#include <string.h>

static int g_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            g_failures++;                                                    \
            (void)fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__,     \
                          __LINE__, #cond);                                  \
        }                                                                    \
    } while (0)

#define CHECK_STR_EQ(actual, expected)                                       \
    do {                                                                     \
        const char *a_ = (actual);                                           \
        const char *e_ = (expected);                                         \
        if (a_ == NULL || e_ == NULL || strcmp(a_, e_) != 0) {               \
            g_failures++;                                                    \
            (void)fprintf(stderr, "%s:%d: expected \"%s\", got \"%s\"\n",    \
                          __FILE__, __LINE__, e_ ? e_ : "(null)",            \
                          a_ ? a_ : "(null)");                               \
        }                                                                    \
    } while (0)

#define TEST_RESULT(name)                                                    \
    (g_failures == 0 ? (void)printf("%s: ok\n", name)                        \
                     : (void)printf("%s: %d failure(s)\n", name, g_failures), \
     g_failures == 0 ? 0 : 1)

#endif /* LITEMUSIC_TEST_UTIL_H */
