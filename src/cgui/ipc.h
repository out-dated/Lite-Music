/*
 * ipc.h - pipes to litemusic-daemon, one JSON object per line.
 */
#ifndef LM_IPC_H
#define LM_IPC_H

#include "lm.h"

#include <pthread.h>
#include <stdint.h>

typedef struct Ipc {
    intptr_t in_fd, out_fd;
    intptr_t pid;
    bool running;
    bool ready;
    bool is_server;
    char path[1024];
    char err[256];

    pthread_t thread;
    pthread_mutex_t lock;
    void *ring;
} Ipc;

bool ipc_start(Ipc *ipc);
void ipc_stop(Ipc *ipc);
bool ipc_send(Ipc *ipc, const char *json);

/* Pop one received line. Caller frees. */
char *ipc_poll(Ipc *ipc);

bool ipc_search(Ipc *ipc, int id, const char *query);
bool ipc_play(Ipc *ipc, const Track *track);
bool ipc_play_restore(Ipc *ipc, const Track *track, int64_t start_ms);
bool ipc_play_index(Ipc *ipc, int index);
bool ipc_toggle(Ipc *ipc);
bool ipc_next(Ipc *ipc);
bool ipc_prev(Ipc *ipc);
bool ipc_seek(Ipc *ipc, int64_t ms);
bool ipc_volume(Ipc *ipc, int volume);
bool ipc_dsp(Ipc *ipc, const Dsp *dsp);
bool ipc_discord(Ipc *ipc, bool enabled, const char *client_id);
bool ipc_state(Ipc *ipc);
bool ipc_lyrics(Ipc *ipc, const Track *track);
bool ipc_download(Ipc *ipc, const Track *track);
bool ipc_suggest(Ipc *ipc, const char *query);

#endif
