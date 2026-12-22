#ifdef _WIN32
/* Discord Rich Presence uses a Unix socket on macOS. The Windows server
 * keeps the same API but does not connect to Discord. */
#include "litemusic/discord_rpc.h"

#include <stddef.h>

lm_discord_rpc *lm_discord_rpc_create(void) { return NULL; }
void lm_discord_rpc_destroy(lm_discord_rpc *rpc) { (void)rpc; }
void lm_discord_rpc_configure(lm_discord_rpc *rpc, int enabled,
                              const char *client_id)
{
    (void)rpc;
    (void)enabled;
    (void)client_id;
}
void lm_discord_rpc_set_activity(lm_discord_rpc *rpc,
                                 const lm_discord_activity *activity)
{
    (void)rpc;
    (void)activity;
}
int lm_discord_rpc_is_connected(lm_discord_rpc *rpc)
{
    (void)rpc;
    return 0;
}
#else
#define _POSIX_C_SOURCE 200809L

#include "litemusic/discord_rpc.h"

#include "yyjson.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#ifndef SO_NOSIGPIPE
#define SO_NOSIGPIPE 0
#endif

#define DISCORD_OP_HANDSHAKE 0u
#define DISCORD_OP_FRAME 1u
#define DISCORD_OP_CLOSE 2u
#define DISCORD_OP_PING 3u
#define DISCORD_OP_PONG 4u
#define DISCORD_MAX_PAYLOAD 60000u
#define DISCORD_INBUF (64u * 1024u)
#define DISCORD_MAX_TEXT 128u

typedef struct stored_activity {
    char details[160];
    char state[160];
    int listening;
    int has_timestamps;
    int64_t start_ms;
    int64_t end_ms;
} stored_activity;

struct lm_discord_rpc {
    pthread_mutex_t lock;
    pthread_cond_t cond;
    pthread_t thread;
    int started;
    int stop;

    int enabled;
    char client_id[64];
    int has_activity;
    stored_activity activity;
    unsigned long version;

    int connected; /* guarded by lock */
    int fd;        /* owned by the worker thread */
};

static int64_t mono_ms(void)
{
    struct timespec ts;

    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + (int64_t)ts.tv_nsec / 1000000;
}

static int64_t wall_ms(void)
{
    struct timespec ts;

    (void)clock_gettime(CLOCK_REALTIME, &ts);
    return (int64_t)ts.tv_sec * 1000 + (int64_t)ts.tv_nsec / 1000000;
}

/* Copy at most max_bytes without cutting a UTF-8 character. Discord wants
 * 2 to 128 characters, so a one-byte value gets a trailing space. */
static void clamp_text(char *dst, size_t dst_size, const char *src,
                       size_t max_bytes)
{
    size_t max = max_bytes;
    size_t n;

    if (dst_size == 0) {
        return;
    }
    if (max > dst_size - 1) {
        max = dst_size - 1;
    }
    if (src == NULL) {
        src = "";
    }
    n = strlen(src);
    if (n > max) {
        n = max;
        while (n > 0 && ((unsigned char)src[n] & 0xC0u) == 0x80u) {
            n--;
        }
    }
    if (n > 0) {
        memcpy(dst, src, n);
    }
    dst[n] = '\0';
    if (n == 1 && dst_size >= 3) {
        dst[1] = ' ';
        dst[2] = '\0';
    }
}

static void stored_from_activity(stored_activity *dst,
                                 const lm_discord_activity *src)
{
    memset(dst, 0, sizeof(*dst));
    if (src == NULL) {
        return;
    }
    if (src->details != NULL) {
        clamp_text(dst->details, sizeof(dst->details), src->details,
                   DISCORD_MAX_TEXT);
    }
    if (src->state != NULL) {
        clamp_text(dst->state, sizeof(dst->state), src->state,
                   DISCORD_MAX_TEXT);
    }
    dst->listening = src->listening ? 1 : 0;
    dst->has_timestamps = src->has_timestamps ? 1 : 0;
    dst->start_ms = src->start_ms;
    dst->end_ms = src->end_ms;
}

static int stored_equal(const stored_activity *a, const stored_activity *b)
{
    return a->listening == b->listening &&
           a->has_timestamps == b->has_timestamps &&
           a->start_ms == b->start_ms && a->end_ms == b->end_ms &&
           strcmp(a->details, b->details) == 0 &&
           strcmp(a->state, b->state) == 0;
}

static void put_le32(unsigned char *out, uint32_t value)
{
    out[0] = (unsigned char)(value & 0xFFu);
    out[1] = (unsigned char)((value >> 8) & 0xFFu);
    out[2] = (unsigned char)((value >> 16) & 0xFFu);
    out[3] = (unsigned char)((value >> 24) & 0xFFu);
}

static uint32_t get_le32(const unsigned char *in)
{
    return (uint32_t)in[0] | ((uint32_t)in[1] << 8) |
           ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
}

static int write_all(int fd, const void *data, size_t len)
{
    const unsigned char *bytes = data;
    size_t offset = 0;

    while (offset < len) {
        ssize_t written = send(fd, bytes + offset, len - offset, 0);
        if (written > 0) {
            offset += (size_t)written;
            continue;
        }
        if (written < 0 && errno == EINTR) {
            continue;
        }
        if (written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd pfd;
            int ready;
            pfd.fd = fd;
            pfd.events = POLLOUT;
            pfd.revents = 0;
            ready = poll(&pfd, 1, 500);
            if (ready > 0 || (ready < 0 && errno == EINTR)) {
                continue;
            }
        }
        return -1;
    }
    return 0;
}

static int send_frame(int fd, uint32_t opcode, const char *payload,
                      size_t len)
{
    unsigned char header[8];

    if (len > DISCORD_MAX_PAYLOAD) {
        return -1;
    }
    put_le32(header, opcode);
    put_le32(header + 4, (uint32_t)len);
    if (write_all(fd, header, sizeof(header)) != 0) {
        return -1;
    }
    if (len > 0 && write_all(fd, payload, len) != 0) {
        return -1;
    }
    return 0;
}

static int connect_ipc(void)
{
    const char *dirs[5];
    char path[256];
    int count = 0;
    int i;
    int slot;

    if (getenv("XDG_RUNTIME_DIR") != NULL &&
        getenv("XDG_RUNTIME_DIR")[0] != '\0') {
        dirs[count++] = getenv("XDG_RUNTIME_DIR");
    }
    if (getenv("TMPDIR") != NULL && getenv("TMPDIR")[0] != '\0') {
        dirs[count++] = getenv("TMPDIR");
    }
    if (getenv("TMP") != NULL && getenv("TMP")[0] != '\0') {
        dirs[count++] = getenv("TMP");
    }
    if (getenv("TEMP") != NULL && getenv("TEMP")[0] != '\0') {
        dirs[count++] = getenv("TEMP");
    }
    dirs[count++] = "/tmp";

    for (slot = 0; slot < 10; slot++) {
        for (i = 0; i < count; i++) {
            struct sockaddr_un addr;
            int fd;
            int n;
            int flags;

            n = snprintf(path, sizeof(path), "%s/discord-ipc-%d", dirs[i],
                         slot);
            if (n <= 0 || (size_t)n >= sizeof(path)) {
                continue;
            }
            fd = socket(AF_UNIX, SOCK_STREAM, 0);
            if (fd < 0) {
                return -1;
            }
            (void)fcntl(fd, F_SETFD, FD_CLOEXEC);
            if (SO_NOSIGPIPE != 0) {
                int one = 1;
                (void)setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one,
                                 sizeof(one));
            }
            memset(&addr, 0, sizeof(addr));
            addr.sun_family = AF_UNIX;
            (void)snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path);
            if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
                flags = fcntl(fd, F_GETFL, 0);
                if (flags >= 0) {
                    (void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);
                }
                return fd;
            }
            (void)close(fd);
        }
    }
    return -1;
}

static char *build_handshake(const char *client_id)
{
    yyjson_mut_doc *doc = yyjson_mut_doc_new(NULL);
    yyjson_mut_val *root;
    char *json;

    if (doc == NULL) {
        return NULL;
    }
    root = yyjson_mut_obj(doc);
    if (root == NULL) {
        yyjson_mut_doc_free(doc);
        return NULL;
    }
    yyjson_mut_doc_set_root(doc, root);
    (void)yyjson_mut_obj_add_int(doc, root, "v", 1);
    (void)yyjson_mut_obj_add_strcpy(doc, root, "client_id",
                                    client_id != NULL ? client_id : "");
    json = yyjson_mut_write(doc, 0, NULL);
    yyjson_mut_doc_free(doc);
    return json;
}

static char *build_set_activity(const stored_activity *activity,
                                const char *nonce)
{
    yyjson_mut_doc *doc = yyjson_mut_doc_new(NULL);
    yyjson_mut_val *root;
    yyjson_mut_val *args;
    char *json;

    if (doc == NULL) {
        return NULL;
    }
    root = yyjson_mut_obj(doc);
    if (root == NULL) {
        yyjson_mut_doc_free(doc);
        return NULL;
    }
    yyjson_mut_doc_set_root(doc, root);
    (void)yyjson_mut_obj_add_str(doc, root, "cmd", "SET_ACTIVITY");
    args = yyjson_mut_obj(doc);
    (void)yyjson_mut_obj_add_int(doc, args, "pid", (int)getpid());
    if (activity == NULL) {
        (void)yyjson_mut_obj_add_null(doc, args, "activity");
    } else {
        yyjson_mut_val *data = yyjson_mut_obj(doc);
        if (activity->listening) {
            (void)yyjson_mut_obj_add_int(doc, data, "type", 2);
        }
        if (activity->details[0] != '\0') {
            (void)yyjson_mut_obj_add_strcpy(doc, data, "details",
                                            activity->details);
        }
        if (activity->state[0] != '\0') {
            (void)yyjson_mut_obj_add_strcpy(doc, data, "state",
                                            activity->state);
        }
        if (activity->has_timestamps) {
            yyjson_mut_val *timestamps = yyjson_mut_obj(doc);
            int64_t start = activity->start_ms;
            if (start <= 0) {
                start = wall_ms();
            }
            (void)yyjson_mut_obj_add_sint(doc, timestamps, "start", start);
            if (activity->end_ms > 0) {
                (void)yyjson_mut_obj_add_sint(doc, timestamps, "end",
                                              activity->end_ms);
            }
            (void)yyjson_mut_obj_add_val(doc, data, "timestamps", timestamps);
        }
        (void)yyjson_mut_obj_add_val(doc, args, "activity", data);
    }
    (void)yyjson_mut_obj_add_val(doc, root, "args", args);
    (void)yyjson_mut_obj_add_str(doc, root, "nonce", nonce);
    json = yyjson_mut_write(doc, 0, NULL);
    yyjson_mut_doc_free(doc);
    return json;
}

static void wait_locked(lm_discord_rpc *rpc, int milliseconds)
{
    struct timespec until;

    (void)clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += milliseconds / 1000;
    until.tv_nsec += (long)(milliseconds % 1000) * 1000000L;
    if (until.tv_nsec >= 1000000000L) {
        until.tv_sec++;
        until.tv_nsec -= 1000000000L;
    }
    (void)pthread_cond_timedwait(&rpc->cond, &rpc->lock, &until);
}

static void drop_connection(lm_discord_rpc *rpc, int *fd, int *ready,
                            unsigned long *sent_version, size_t *inlen)
{
    if (*fd >= 0) {
        (void)close(*fd);
    }
    *fd = -1;
    *ready = 0;
    *sent_version = 0;
    *inlen = 0;
    pthread_mutex_lock(&rpc->lock);
    rpc->connected = 0;
    if (!rpc->stop) {
        wait_locked(rpc, 1500);
    }
    pthread_mutex_unlock(&rpc->lock);
}

static void *discord_main(void *arg)
{
    lm_discord_rpc *rpc = arg;
    int fd = -1;
    int ready = 0;
    int64_t handshake_at = 0;
    unsigned long sent_version = 0;
    unsigned long sequence = 0;
    unsigned char inbuf[DISCORD_INBUF];
    size_t inlen = 0;

    for (;;) {
        int enabled;
        char client_id[64];
        int has_activity;
        stored_activity activity;
        unsigned long version;
        int active;

        pthread_mutex_lock(&rpc->lock);
        if (rpc->stop) {
            pthread_mutex_unlock(&rpc->lock);
            break;
        }
        enabled = rpc->enabled;
        (void)snprintf(client_id, sizeof(client_id), "%s", rpc->client_id);
        has_activity = rpc->has_activity;
        activity = rpc->activity;
        version = rpc->version;
        active = enabled && client_id[0] != '\0' && has_activity;
        if (!active) {
            int old_ready = ready;
            pthread_mutex_unlock(&rpc->lock);
            if (fd >= 0) {
                if (old_ready) {
                    char nonce[48];
                    char *json;
                    (void)snprintf(nonce, sizeof(nonce), "lm-%d-%lu",
                                   (int)getpid(), ++sequence);
                    json = build_set_activity(NULL, nonce);
                    if (json != NULL) {
                        (void)send_frame(fd, DISCORD_OP_FRAME, json,
                                         strlen(json));
                        free(json);
                    }
                }
                (void)close(fd);
                fd = -1;
                ready = 0;
                sent_version = 0;
                inlen = 0;
                pthread_mutex_lock(&rpc->lock);
                rpc->connected = 0;
                pthread_mutex_unlock(&rpc->lock);
            }
            pthread_mutex_lock(&rpc->lock);
            if (!rpc->stop) {
                wait_locked(rpc, 1000);
            }
            pthread_mutex_unlock(&rpc->lock);
            continue;
        }
        pthread_mutex_unlock(&rpc->lock);

        if (fd < 0) {
            char *handshake;
            int ok;

            fd = connect_ipc();
            ready = 0;
            sent_version = 0;
            inlen = 0;
            handshake_at = mono_ms();
            if (fd < 0) {
                pthread_mutex_lock(&rpc->lock);
                if (!rpc->stop) {
                    wait_locked(rpc, 1500);
                }
                pthread_mutex_unlock(&rpc->lock);
                continue;
            }
            handshake = build_handshake(client_id);
            ok = handshake != NULL &&
                 send_frame(fd, DISCORD_OP_HANDSHAKE, handshake,
                            strlen(handshake)) == 0;
            free(handshake);
            if (!ok) {
                drop_connection(rpc, &fd, &ready, &sent_version, &inlen);
                continue;
            }
        }

        if (ready && sent_version != version) {
            char nonce[48];
            char *json;
            int ok;

            (void)snprintf(nonce, sizeof(nonce), "lm-%d-%lu", (int)getpid(),
                           ++sequence);
            json = build_set_activity(&activity, nonce);
            ok = json != NULL &&
                 send_frame(fd, DISCORD_OP_FRAME, json, strlen(json)) == 0;
            free(json);
            if (!ok) {
                drop_connection(rpc, &fd, &ready, &sent_version, &inlen);
                continue;
            }
            sent_version = version;
        }

        {
            struct pollfd pfd;
            int timeout = ready ? 150 : 100;
            int polled;

            pfd.fd = fd;
            pfd.events = POLLIN;
            pfd.revents = 0;
            polled = poll(&pfd, 1, timeout);
            if (polled > 0 &&
                (pfd.revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
                int disconnect = 0;
                ssize_t received = recv(fd, inbuf + inlen,
                                        sizeof(inbuf) - inlen, 0);
                if (received > 0) {
                    size_t offset = 0;
                    inlen += (size_t)received;
                    while (inlen - offset >= 8) {
                        uint32_t opcode = get_le32(inbuf + offset);
                        uint32_t length = get_le32(inbuf + offset + 4);
                        size_t payload_at = offset + 8;

                        if (length > DISCORD_MAX_PAYLOAD) {
                            disconnect = 1;
                            break;
                        }
                        if (inlen - payload_at < (size_t)length) {
                            break;
                        }
                        if (opcode == DISCORD_OP_PING) {
                            if (send_frame(fd, DISCORD_OP_PONG,
                                           (const char *)(inbuf + payload_at),
                                           (size_t)length) != 0) {
                                disconnect = 1;
                            }
                        } else if (opcode == DISCORD_OP_CLOSE) {
                            disconnect = 1;
                        } else if (opcode == DISCORD_OP_FRAME) {
                            char *text = malloc((size_t)length + 1);
                            if (text != NULL) {
                                yyjson_doc *doc;
                                memcpy(text, inbuf + payload_at,
                                       (size_t)length);
                                text[length] = '\0';
                                doc = yyjson_read(text, (size_t)length, 0);
                                if (doc != NULL) {
                                    yyjson_val *root = yyjson_doc_get_root(doc);
                                    if (yyjson_is_obj(root)) {
                                        const char *event = yyjson_get_str(
                                            yyjson_obj_get(root, "evt"));
                                        if (event != NULL &&
                                            strcmp(event, "READY") == 0 &&
                                            !ready) {
                                            ready = 1;
                                            sent_version = 0;
                                            pthread_mutex_lock(&rpc->lock);
                                            rpc->connected = 1;
                                            pthread_mutex_unlock(
                                                &rpc->lock);
                                        }
                                    }
                                    yyjson_doc_free(doc);
                                }
                                free(text);
                            }
                        }
                        offset = payload_at + (size_t)length;
                        if (disconnect) {
                            break;
                        }
                    }
                    if (!disconnect && offset > 0) {
                        memmove(inbuf, inbuf + offset, inlen - offset);
                        inlen -= offset;
                    }
                } else if (received == 0) {
                    disconnect = 1;
                } else if (errno != EINTR && errno != EAGAIN &&
                           errno != EWOULDBLOCK) {
                    disconnect = 1;
                }
                if (disconnect) {
                    drop_connection(rpc, &fd, &ready, &sent_version, &inlen);
                    continue;
                }
            } else if (polled < 0 && errno != EINTR) {
                drop_connection(rpc, &fd, &ready, &sent_version, &inlen);
                continue;
            }
        }

        if (!ready && mono_ms() - handshake_at > 4000) {
            drop_connection(rpc, &fd, &ready, &sent_version, &inlen);
        }
    }

    if (fd >= 0) {
        if (ready) {
            char nonce[48];
            char *json;
            (void)snprintf(nonce, sizeof(nonce), "lm-%d-%lu", (int)getpid(),
                           ++sequence);
            json = build_set_activity(NULL, nonce);
            if (json != NULL) {
                (void)send_frame(fd, DISCORD_OP_FRAME, json, strlen(json));
                free(json);
            }
        }
        (void)close(fd);
    }
    pthread_mutex_lock(&rpc->lock);
    rpc->connected = 0;
    pthread_mutex_unlock(&rpc->lock);
    return NULL;
}

lm_discord_rpc *lm_discord_rpc_create(void)
{
    lm_discord_rpc *rpc = calloc(1, sizeof(*rpc));

    if (rpc == NULL) {
        return NULL;
    }
    pthread_mutex_init(&rpc->lock, NULL);
    pthread_cond_init(&rpc->cond, NULL);
    rpc->fd = -1;
    if (pthread_create(&rpc->thread, NULL, discord_main, rpc) != 0) {
        pthread_cond_destroy(&rpc->cond);
        pthread_mutex_destroy(&rpc->lock);
        free(rpc);
        return NULL;
    }
    rpc->started = 1;
    return rpc;
}

void lm_discord_rpc_destroy(lm_discord_rpc *rpc)
{
    if (rpc == NULL) {
        return;
    }
    pthread_mutex_lock(&rpc->lock);
    rpc->stop = 1;
    pthread_cond_broadcast(&rpc->cond);
    pthread_mutex_unlock(&rpc->lock);
    if (rpc->started) {
        (void)pthread_join(rpc->thread, NULL);
    }
    pthread_cond_destroy(&rpc->cond);
    pthread_mutex_destroy(&rpc->lock);
    free(rpc);
}

void lm_discord_rpc_configure(lm_discord_rpc *rpc, int enabled,
                              const char *client_id)
{
    const char *id = client_id != NULL ? client_id : "";
    int changed;

    if (rpc == NULL) {
        return;
    }
    pthread_mutex_lock(&rpc->lock);
    changed = rpc->enabled != (enabled ? 1 : 0) ||
              strcmp(rpc->client_id, id) != 0;
    if (changed) {
        rpc->enabled = enabled ? 1 : 0;
        (void)snprintf(rpc->client_id, sizeof(rpc->client_id), "%s", id);
        rpc->version++;
        pthread_cond_broadcast(&rpc->cond);
    }
    pthread_mutex_unlock(&rpc->lock);
}

void lm_discord_rpc_set_activity(lm_discord_rpc *rpc,
                                 const lm_discord_activity *activity)
{
    stored_activity next;

    if (rpc == NULL) {
        return;
    }
    pthread_mutex_lock(&rpc->lock);
    if (activity == NULL) {
        if (rpc->has_activity) {
            rpc->has_activity = 0;
            memset(&rpc->activity, 0, sizeof(rpc->activity));
            rpc->version++;
            pthread_cond_broadcast(&rpc->cond);
        }
        pthread_mutex_unlock(&rpc->lock);
        return;
    }
    stored_from_activity(&next, activity);
    if (!rpc->has_activity || !stored_equal(&rpc->activity, &next)) {
        rpc->activity = next;
        rpc->has_activity = 1;
        rpc->version++;
        pthread_cond_broadcast(&rpc->cond);
    }
    pthread_mutex_unlock(&rpc->lock);
}

int lm_discord_rpc_is_connected(lm_discord_rpc *rpc)
{
    int connected;

    if (rpc == NULL) {
        return 0;
    }
    pthread_mutex_lock(&rpc->lock);
    connected = rpc->connected;
    pthread_mutex_unlock(&rpc->lock);
    return connected;
}

#endif
