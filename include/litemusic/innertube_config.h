/*
 * innertube_config.h - InnerTube client profile and request defaults.
 *
 * All InnerTube POSTs need a matching context.client and User-Agent, plus
 * the public web API key. These values live here, in one struct, so that
 * Phase 2 request builders never hardcode them.
 *
 * Ownership: strings are heap allocated and owned by the struct.
 * lm_innertube_config_init() sets the defaults for the "ANDROID_MUSIC"
 * profile. That client returns music shelves and watch queues; the plain
 * WEB client returns video results instead.
 */
#ifndef LITEMUSIC_INNERTUBE_CONFIG_H
#define LITEMUSIC_INNERTUBE_CONFIG_H

#include <stddef.h>
#include <stdint.h>
#include "litemusic/status.h"

typedef struct lm_innertube_config {
    char *client_name;    /* context.client.clientName, e.g. "WEB" */
    char *client_version;  /* context.client.clientVersion */
    char *api_key;         /* key query parameter */
    char *user_agent;      /* must be consistent with client_name */
    char *hl;              /* UI / content language, e.g. "en" */
    char *gl;              /* content region, e.g. "US" */
    char *os_name;         /* optional, e.g. "Android" */
    char *os_version;      /* optional, e.g. "11" */
    char *device_make;     /* optional, e.g. "Oculus" */
    char *device_model;    /* optional, e.g. "Quest 3" */
    int android_sdk_version; /* optional; > 0 adds Android client fields */
    long timeout_ms;       /* per HTTP request */
    size_t max_body_bytes; /* response size limit */
} lm_innertube_config;

/* Fill cfg with the default ANDROID_MUSIC profile. Use android_sdk_version 0
 * and clear os_name/os_version to switch to a web-like client. */
lm_status lm_innertube_config_init(lm_innertube_config *cfg);

/* Fill cfg with the ANDROID_VR profile used by the player endpoint. That
 * client returns direct audio stream URLs without a login. */
lm_status lm_innertube_config_init_vr(lm_innertube_config *cfg);

/* Release all owned strings and zero the struct. */
void lm_innertube_config_free(lm_innertube_config *cfg);

/* Deep copy src into dst (dst is initialised first). */
lm_status lm_innertube_config_copy(lm_innertube_config *dst,
                                   const lm_innertube_config *src);

/* Check that all required fields are set and settings are sane. */
lm_status lm_innertube_config_validate(const lm_innertube_config *cfg,
                                       char err[LM_ERR_BUF]);

#endif /* LITEMUSIC_INNERTUBE_CONFIG_H */
