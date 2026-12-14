#include "litemusic/innertube_config.h"

#include <stdlib.h>
#include <string.h>

#include "litemusic/util.h"

/* Public InnerTube key used by the YouTube clients. */
#define LM_INNERTUBE_KEY "AIzaSyAO_FJ2SlqU8Q4STEHLGCilw_Y9_11qcW8"
#define LM_INNERTUBE_CLIENT "ANDROID_MUSIC"
#define LM_INNERTUBE_VERSION "7.27.52"
#define LM_INNERTUBE_OS_NAME "Android"
#define LM_INNERTUBE_OS_VERSION "11"
#define LM_INNERTUBE_SDK 30
#define LM_INNERTUBE_UA \
    "Mozilla/5.0 (Linux; Android 11; Pixel 5) AppleWebKit/537.36 " \
    "(KHTML, like Gecko) Chrome/126.0.0.0 Mobile Safari/537.36"

/* The VISIONOS client returns direct audio URLs without a cipher, a PO token
 * or a sign-in. The old ANDROID_VR client stopped receiving stream URLs, so
 * this is the player identity. (Mechanic taken from the LiMusic project.) */
#define LM_VISIONOS_UA \
    "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) " \
    "AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 " \
    "Safari/605.1.15"

static lm_status set_all(lm_innertube_config *cfg, const char *client_name,
                         const char *client_version, const char *api_key,
                         const char *user_agent, const char *hl, const char *gl,
                         const char *os_name, const char *os_version,
                         const char *device_make, const char *device_model)
{
    cfg->client_name = lm_str_dup(client_name);
    cfg->client_version = lm_str_dup(client_version);
    cfg->api_key = lm_str_dup(api_key);
    cfg->user_agent = lm_str_dup(user_agent);
    cfg->hl = lm_str_dup(hl);
    cfg->gl = lm_str_dup(gl);
    cfg->os_name = lm_str_dup(os_name);
    cfg->os_version = lm_str_dup(os_version);
    cfg->device_make = lm_str_dup(device_make);
    cfg->device_model = lm_str_dup(device_model);
    if (cfg->client_name == NULL || cfg->client_version == NULL ||
        cfg->api_key == NULL || cfg->user_agent == NULL || cfg->hl == NULL ||
        cfg->gl == NULL ||
        (os_name != NULL && cfg->os_name == NULL) ||
        (os_version != NULL && cfg->os_version == NULL) ||
        (device_make != NULL && cfg->device_make == NULL) ||
        (device_model != NULL && cfg->device_model == NULL)) {
        lm_innertube_config_free(cfg);
        return LM_ERR_NOMEM;
    }
    return LM_OK;
}

lm_status lm_innertube_config_init(lm_innertube_config *cfg)
{
    if (cfg == NULL) {
        return LM_ERR_INVALID_ARG;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->timeout_ms = 15000;
    cfg->max_body_bytes = 8u * 1024u * 1024u; /* browse bodies can be large */
    cfg->android_sdk_version = LM_INNERTUBE_SDK;
    return set_all(cfg, LM_INNERTUBE_CLIENT, LM_INNERTUBE_VERSION,
                   LM_INNERTUBE_KEY, LM_INNERTUBE_UA, "en", "US",
                   LM_INNERTUBE_OS_NAME, LM_INNERTUBE_OS_VERSION, NULL, NULL);
}

lm_status lm_innertube_config_init_vr(lm_innertube_config *cfg)
{
    if (cfg == NULL) {
        return LM_ERR_INVALID_ARG;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->timeout_ms = 15000;
    cfg->max_body_bytes = 4u * 1024u * 1024u;
    cfg->android_sdk_version = 0; /* visionOS is not Android */
    return set_all(cfg, "VISIONOS", "0.1", LM_INNERTUBE_KEY,
                   LM_VISIONOS_UA, "en", "US", "visionOS",
                   "1.3.21O771", "Apple", "RealityDevice14,1");
}

void lm_innertube_config_free(lm_innertube_config *cfg)
{
    if (cfg == NULL) {
        return;
    }
    free(cfg->client_name);
    free(cfg->client_version);
    free(cfg->api_key);
    free(cfg->user_agent);
    free(cfg->hl);
    free(cfg->gl);
    free(cfg->os_name);
    free(cfg->os_version);
    free(cfg->device_make);
    free(cfg->device_model);
    memset(cfg, 0, sizeof(*cfg));
}

lm_status lm_innertube_config_copy(lm_innertube_config *dst,
                                   const lm_innertube_config *src)
{
    lm_status status;

    if (dst == NULL || src == NULL) {
        return LM_ERR_INVALID_ARG;
    }
    memset(dst, 0, sizeof(*dst));
    status = set_all(dst, src->client_name, src->client_version, src->api_key,
                     src->user_agent, src->hl, src->gl, src->os_name,
                     src->os_version, src->device_make, src->device_model);
    if (status != LM_OK) {
        return status;
    }
    dst->android_sdk_version = src->android_sdk_version;
    dst->timeout_ms = src->timeout_ms;
    dst->max_body_bytes = src->max_body_bytes;
    return LM_OK;
}

lm_status lm_innertube_config_validate(const lm_innertube_config *cfg,
                                       char err[LM_ERR_BUF])
{
    if (cfg == NULL) {
        lm_err_set(err, "config is NULL");
        return LM_ERR_INVALID_ARG;
    }
    if (cfg->client_name == NULL || cfg->client_name[0] == '\0') {
        lm_err_set(err, "config.client_name is empty");
        return LM_ERR_INVALID_ARG;
    }
    if (cfg->client_version == NULL || cfg->client_version[0] == '\0') {
        lm_err_set(err, "config.client_version is empty");
        return LM_ERR_INVALID_ARG;
    }
    if (cfg->api_key == NULL || cfg->api_key[0] == '\0') {
        lm_err_set(err, "config.api_key is empty");
        return LM_ERR_INVALID_ARG;
    }
    if (cfg->user_agent == NULL || cfg->user_agent[0] == '\0') {
        lm_err_set(err, "config.user_agent is empty");
        return LM_ERR_INVALID_ARG;
    }
    if (cfg->hl == NULL || cfg->hl[0] == '\0' || cfg->gl == NULL ||
        cfg->gl[0] == '\0') {
        lm_err_set(err, "config.hl and config.gl must be set");
        return LM_ERR_INVALID_ARG;
    }
    if (cfg->android_sdk_version < 0) {
        lm_err_set(err, "config.android_sdk_version must be >= 0");
        return LM_ERR_INVALID_ARG;
    }
    if (cfg->android_sdk_version > 0 &&
        (cfg->os_name == NULL || cfg->os_name[0] == '\0' ||
         cfg->os_version == NULL || cfg->os_version[0] == '\0')) {
        lm_err_set(err, "config.os_name and config.os_version are needed "
                        "for an Android client");
        return LM_ERR_INVALID_ARG;
    }
    if (cfg->timeout_ms <= 0) {
        lm_err_set(err, "config.timeout_ms must be > 0");
        return LM_ERR_INVALID_ARG;
    }
    if (cfg->max_body_bytes == 0) {
        lm_err_set(err, "config.max_body_bytes must be > 0");
        return LM_ERR_INVALID_ARG;
    }
    return LM_OK;
}
