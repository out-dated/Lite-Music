/*
 * json.h - small, defensive helpers on top of yyjson (vendored).
 *
 * Ownership:
 *  - lm_json owns a private copy of the input text and the parsed document.
 *    Release it with lm_json_free(). All yyjson_val pointers obtained from a
 *    document are borrowed and valid only while that lm_json lives.
 *  - lm_json_dup_str() returns a new heap string owned by the caller.
 *
 * Path syntax: dot separated object keys with optional array indexes,
 * e.g. "contents.singleColumnBrowseResultsRenderer.tabs[0].tabRenderer".
 * Missing keys and wrong types do not crash; they yield the default value
 * and (for the lm_json_get_* functions) LM_ERR_NOT_FOUND / LM_ERR_TYPE.
 */
#ifndef LITEMUSIC_JSON_H
#define LITEMUSIC_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "litemusic/status.h"
#include "yyjson.h"

typedef struct lm_json {
    char *text;    /* owned copy of the parsed bytes */
    yyjson_doc *doc; /* owned */
    yyjson_val *root; /* borrowed from doc */
} lm_json;

/* Parse len bytes of JSON. Flags are yyjson_read_flag values (0 for strict
 * RFC 8259, YYJSON_READ_ALLOW_COMMENTS for lenient). NUL bytes are kept. */
lm_status lm_json_parse(lm_json *json, const char *data, size_t len,
                        uint32_t flags, char err[LM_ERR_BUF]);

void lm_json_free(lm_json *json);

/* Borrowed root value of the document (NULL when json is empty). */
yyjson_val *lm_json_root_of(const lm_json *json);

/* Resolve a path from a value (usually lm_json_root()). NULL if absent. */
yyjson_val *lm_json_get(yyjson_val *root, const char *path);

/* Typed accessors. Return def when the value is missing or of another type.
 * Names ending in _checked set err and return a status instead. */
const char *lm_json_get_str(yyjson_val *root, const char *path,
                            const char *def);
int64_t lm_json_get_i64(yyjson_val *root, const char *path, int64_t def);
double lm_json_get_double(yyjson_val *root, const char *path, double def);
bool lm_json_get_bool(yyjson_val *root, const char *path, bool def);

/* Heap copy of a string at path; NULL when missing, empty or no memory. */
char *lm_json_dup_str(yyjson_val *root, const char *path, char err[LM_ERR_BUF]);

/* Array helpers. arr may be NULL. */
size_t lm_json_arr_size(yyjson_val *arr);
yyjson_val *lm_json_arr_get(yyjson_val *arr, size_t index);

/* Debug description ("object", "array", "string", ...). */
const char *lm_json_type_name(yyjson_val *value);

#endif /* LITEMUSIC_JSON_H */
