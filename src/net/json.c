#include "litemusic/json.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "litemusic/util.h"

lm_status lm_json_parse(lm_json *json, const char *data, size_t len,
                        uint32_t flags, char err[LM_ERR_BUF])
{
    yyjson_read_err read_err;
    char *copy;

    if (json == NULL || data == NULL) {
        lm_err_set(err, "json: json or data is NULL");
        return LM_ERR_INVALID_ARG;
    }
    memset(json, 0, sizeof(*json));
    memset(&read_err, 0, sizeof(read_err));

    copy = malloc(len + 1);
    if (copy == NULL) {
        lm_err_set(err, "json: out of memory (%zu bytes)", len);
        return LM_ERR_NOMEM;
    }
    memcpy(copy, data, len);
    copy[len] = '\0';

    json->doc = yyjson_read_opts(copy, len, flags, NULL, &read_err);
    if (json->doc == NULL) {
        lm_err_set(err, "json: invalid json at byte %zu: %s", read_err.pos,
                   read_err.msg != NULL ? read_err.msg : "parse error");
        free(copy);
        return LM_ERR_PARSE;
    }
    json->text = copy;
    json->root = yyjson_doc_get_root(json->doc);
    return LM_OK;
}

yyjson_val *lm_json_root_of(const lm_json *json)
{
    return json == NULL ? NULL : json->root;
}

void lm_json_free(lm_json *json)
{
    if (json == NULL) {
        return;
    }
    if (json->doc != NULL) {
        yyjson_doc_free(json->doc);
    }
    free(json->text);
    memset(json, 0, sizeof(*json));
}

static int lm_parse_index(const char *path, size_t *pos, size_t *out)
{
    size_t i = *pos;
    size_t value = 0;
    int digits = 0;

    if (path[i] != '[') {
        return -1;
    }
    i++;
    while (isdigit((unsigned char)path[i])) {
        if (value > ((size_t)-1 - 9) / 10) {
            return -1;
        }
        value = value * 10 + (size_t)(path[i] - '0');
        i++;
        digits = 1;
    }
    if (!digits || path[i] != ']') {
        return -1;
    }
    *pos = i + 1;
    *out = value;
    return 0;
}

yyjson_val *lm_json_get(yyjson_val *root, const char *path)
{
    size_t pos = 0;
    yyjson_val *cur = root;

    if (root == NULL || path == NULL) {
        return NULL;
    }
    while (path[pos] != '\0') {
        if (path[pos] == '[') {
            size_t index = 0;
            if (!yyjson_is_arr(cur) || lm_parse_index(path, &pos, &index) != 0) {
                return NULL;
            }
            cur = yyjson_arr_get(cur, index);
            if (cur == NULL) {
                return NULL;
            }
        } else {
            size_t start = pos;
            while (path[pos] != '\0' && path[pos] != '.' && path[pos] != '[') {
                pos++;
            }
            if (pos == start || !yyjson_is_obj(cur)) {
                return NULL;
            }
            cur = yyjson_obj_getn(cur, path + start, pos - start);
            if (cur == NULL) {
                return NULL;
            }
        }
        if (path[pos] == '.') {
            pos++;
            if (path[pos] == '\0') {
                return NULL;
            }
        } else if (path[pos] != '\0' && path[pos] != '[') {
            return NULL;
        }
    }
    return cur;
}

const char *lm_json_get_str(yyjson_val *root, const char *path,
                            const char *def)
{
    yyjson_val *value = lm_json_get(root, path);

    if (value == NULL || !yyjson_is_str(value)) {
        return def;
    }
    return yyjson_get_str(value);
}

int64_t lm_json_get_i64(yyjson_val *root, const char *path, int64_t def)
{
    yyjson_val *value = lm_json_get(root, path);

    if (value == NULL) {
        return def;
    }
    if (yyjson_is_int(value)) {
        return yyjson_get_sint(value);
    }
    if (yyjson_is_uint(value) && yyjson_get_uint(value) <= (uint64_t)INT64_MAX) {
        return (int64_t)yyjson_get_uint(value);
    }
    if (yyjson_is_str(value)) {
        char *end = NULL;
        long long parsed;
        const char *text = yyjson_get_str(value);
        if (text == NULL || text[0] == '\0') {
            return def;
        }
        parsed = strtoll(text, &end, 10);
        if (end != NULL && *end == '\0') {
            return (int64_t)parsed;
        }
    }
    return def;
}

double lm_json_get_double(yyjson_val *root, const char *path, double def)
{
    yyjson_val *value = lm_json_get(root, path);

    if (value == NULL) {
        return def;
    }
    if (yyjson_is_num(value)) {
        return yyjson_get_num(value);
    }
    if (yyjson_is_str(value)) {
        char *end = NULL;
        double parsed = strtod(yyjson_get_str(value), &end);
        if (end != NULL && *end == '\0') {
            return parsed;
        }
    }
    return def;
}

bool lm_json_get_bool(yyjson_val *root, const char *path, bool def)
{
    yyjson_val *value = lm_json_get(root, path);

    if (value == NULL) {
        return def;
    }
    if (yyjson_is_bool(value)) {
        return yyjson_get_bool(value);
    }
    /* Small integer flags are common on the wire ("normalize":1). */
    if (yyjson_is_int(value)) {
        return yyjson_get_sint(value) != 0;
    }
    if (yyjson_is_uint(value)) {
        return yyjson_get_uint(value) != 0;
    }
    return def;
}

char *lm_json_dup_str(yyjson_val *root, const char *path, char err[LM_ERR_BUF])
{
    yyjson_val *value = lm_json_get(root, path);
    const char *text;
    size_t len;
    char *copy;

    if (value == NULL) {
        lm_err_set(err, "json: path '%s' not found", path != NULL ? path : "");
        return NULL;
    }
    if (!yyjson_is_str(value)) {
        lm_err_set(err, "json: path '%s' is %s, expected string",
                   path != NULL ? path : "", lm_json_type_name(value));
        return NULL;
    }
    text = yyjson_get_str(value);
    len = yyjson_get_len(value);
    if (text == NULL || len == 0) {
        lm_err_set(err, "json: path '%s' is an empty string", path);
        return NULL;
    }
    copy = malloc(len + 1);
    if (copy == NULL) {
        lm_err_set(err, "json: out of memory");
        return NULL;
    }
    memcpy(copy, text, len);
    copy[len] = '\0';
    return copy;
}

size_t lm_json_arr_size(yyjson_val *arr)
{
    if (arr == NULL || !yyjson_is_arr(arr)) {
        return 0;
    }
    return yyjson_arr_size(arr);
}

yyjson_val *lm_json_arr_get(yyjson_val *arr, size_t index)
{
    if (arr == NULL || !yyjson_is_arr(arr)) {
        return NULL;
    }
    return yyjson_arr_get(arr, index);
}

const char *lm_json_type_name(yyjson_val *value)
{
    if (value == NULL) {
        return "missing";
    }
    if (yyjson_is_null(value)) {
        return "null";
    }
    if (yyjson_is_obj(value)) {
        return "object";
    }
    if (yyjson_is_arr(value)) {
        return "array";
    }
    if (yyjson_is_str(value)) {
        return "string";
    }
    if (yyjson_is_bool(value)) {
        return "bool";
    }
    if (yyjson_is_num(value)) {
        return "number";
    }
    return "unknown";
}
