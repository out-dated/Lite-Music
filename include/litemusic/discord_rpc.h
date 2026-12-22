/*
 * discord_rpc.h - minimal Discord Rich Presence client over the local IPC
 * socket. It needs only the Discord desktop app and an application ID.
 *
 * The client runs on its own thread. configure() and set_activity() only
 * update the desired state and wake that thread, so callers never block on
 * Discord. When Discord is closed or not installed, the client waits and
 * reconnects by itself.
 */
#ifndef LITEMUSIC_DISCORD_RPC_H
#define LITEMUSIC_DISCORD_RPC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct lm_discord_rpc lm_discord_rpc;

typedef struct lm_discord_activity {
    const char *details; /* first line, for example the song title */
    const char *state;   /* second line, for example the artist */
    int listening;       /* 1 shows "Listening to ..." instead of "Playing" */
    int has_timestamps;  /* 1 shows an elapsed bar from start_ms */
    int64_t start_ms;    /* Unix time in milliseconds */
    int64_t end_ms;      /* Unix time in milliseconds, 0 for no end */
} lm_discord_activity;

/* Start the worker thread. Returns NULL when the thread cannot start. */
lm_discord_rpc *lm_discord_rpc_create(void);

/* Stop the worker thread, clear the presence and free the client. */
void lm_discord_rpc_destroy(lm_discord_rpc *rpc);

/* Set the switch and the Discord application ID (a numeric string). */
void lm_discord_rpc_configure(lm_discord_rpc *rpc, int enabled,
                              const char *client_id);

/* Set the activity, or pass NULL to clear it. Strings are capped to the
 * Discord limits (128 bytes each). */
void lm_discord_rpc_set_activity(lm_discord_rpc *rpc,
                                 const lm_discord_activity *activity);

/* True while the IPC handshake with Discord is complete. */
int lm_discord_rpc_is_connected(lm_discord_rpc *rpc);

#ifdef __cplusplus
}
#endif

#endif /* LITEMUSIC_DISCORD_RPC_H */
