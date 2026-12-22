#include "ipc.h"

#include "litemusic/os_paths.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <io.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <unistd.h>
#endif

#define RING 512

typedef struct Ring {
    pthread_mutex_t lock;
    char *line[RING];
    int head, tail;
} Ring;

static bool executable(const char *path)
{
#ifdef _WIN32
    return path != NULL && path[0] != '\0' && _access(path, 0) == 0;
#else
    return path != NULL && path[0] != '\0' && access(path, X_OK) == 0;
#endif
}

#define SERVER_PORT 52023

static bool find_program(const char *name, const char *env_name, char *out,
                         size_t size)
{
    const char *env = getenv(env_name);
    char exe[1024] = "";
    char dir[1024] = "";
    const char *candidates[8];
    char a[1200], b[1200], c[1200], d[1200], e[1200];
    int i;

    (void)exe;
    if (executable(env)) {
        lm_copy(out, size, env);
        return true;
    }
    lm_os_exe_dir(dir, sizeof(dir));
#ifdef _WIN32
    {
        char exename[256];
        snprintf(exename, sizeof(exename), "%s.exe", name);
        snprintf(a, sizeof(a), "%s/%s", dir, exename);
        snprintf(b, sizeof(b), "%s/resources/%s", dir, exename);
        snprintf(c, sizeof(c), "%s/../../build/%s", dir, exename);
        snprintf(d, sizeof(d), "build/%s", exename);
        snprintf(e, sizeof(e), ".\%s", exename);
        candidates[0] = a;
        candidates[1] = b;
        candidates[2] = c;
        candidates[3] = d;
        candidates[4] = e;
        candidates[5] = exename;
        candidates[6] = NULL;
    }
#else
    snprintf(a, sizeof(a), "%s/%s", dir, name);
    snprintf(b, sizeof(b), "%s/../Resources/%s", dir, name);
    snprintf(c, sizeof(c), "%s/../../build/%s", dir, name);
    snprintf(d, sizeof(d), "build/%s", name);
    snprintf(e, sizeof(e), "%s/%s", dir, name);
    candidates[0] = a;
    candidates[1] = b;
    candidates[2] = c;
    candidates[3] = d;
    candidates[4] = e;
    candidates[5] = name;
    candidates[6] = NULL;
#endif

    for (i = 0; candidates[i] != NULL; i++) {
        if (executable(candidates[i])) {
            lm_copy(out, size, candidates[i]);
            return true;
        }
    }
    return false;
}

#ifdef _WIN32
typedef SOCKET lm_sock;
#define LM_BAD_SOCK INVALID_SOCKET
#define lm_sock_close closesocket
#else
typedef int lm_sock;
#define LM_BAD_SOCK (-1)
#define lm_sock_close close
#endif

static intptr_t connect_server(void)
{
    lm_sock fd;
    int yes = 1;
    struct sockaddr_in addr;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == LM_BAD_SOCK) {
        return -1;
    }
#ifdef SO_NOSIGPIPE
    (void)setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof(yes));
#endif
    (void)setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char *)&yes,
                     sizeof(yes));
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(0x7f000001u);
    addr.sin_port = htons(SERVER_PORT);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        lm_sock_close(fd);
        return -1;
    }
    return (intptr_t)fd;
}

#ifdef _WIN32
static intptr_t spawn_server(const char *path)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char cmd[1400];
    char dir[1024];

    snprintf(cmd, sizeof(cmd), "\"%s\"", path);
    lm_os_exe_dir(dir, sizeof(dir));
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    if (!CreateProcessA(path, cmd, NULL, NULL, FALSE,
                        DETACHED_PROCESS | CREATE_NO_WINDOW, NULL, dir, &si,
                        &pi)) {
        return -1;
    }
    CloseHandle(pi.hThread);
    return (intptr_t)pi.hProcess;
}
#else
static pid_t spawn_server(const char *path)
{
    pid_t pid = fork();
    char log_path[1024];
    const char *tmp = getenv("TMPDIR");

    if (pid != 0) {
        return pid;
    }
    (void)setsid();
    snprintf(log_path, sizeof(log_path), "%s/litemusic-server.log",
             tmp != NULL && tmp[0] != '\0' ? tmp : "/tmp");
    {
        int in = open("/dev/null", O_RDONLY);
        int out = open(log_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (in >= 0) {
            (void)dup2(in, STDIN_FILENO);
            if (in > 2) {
                close(in);
            }
        }
        if (out >= 0) {
            (void)dup2(out, STDOUT_FILENO);
            (void)dup2(out, STDERR_FILENO);
            if (out > 2) {
                close(out);
            }
        }
    }
    execl(path, "litemusic-server", (char *)NULL);
    _exit(127);
}
#endif

static void *reader_main(void *arg);

static bool ipc_attach_fd(Ipc *ipc, intptr_t fd, intptr_t pid)
{
    Ring *ring;

    ipc->in_fd = fd;
    ipc->out_fd = fd;
    ipc->pid = pid;
    ipc->is_server = true;
    ipc->running = true;
    ring = calloc(1, sizeof(*ring));
    if (ring == NULL) {
        ipc->running = false;
        lm_sock_close((lm_sock)fd);
        return false;
    }
    pthread_mutex_init(&ring->lock, NULL);
    ipc->ring = ring;
    pthread_mutex_init(&ipc->lock, NULL);
    if (pthread_create(&ipc->thread, NULL, reader_main, ipc) != 0) {
        snprintf(ipc->err, sizeof(ipc->err), "cannot start the IPC reader");
        ipc->running = false;
        lm_sock_close((lm_sock)fd);
        return false;
    }
    return true;
}

/* Start litemusic-server (or reuse one that is already listening) and talk
 * JSON lines over loopback TCP. The server is ready before audio starts, so
 * the window opens at once and the first play request does not wait for
 * YouTube session setup in the GUI process. */
static bool ipc_start_server(Ipc *ipc)
{
    intptr_t fd;
    intptr_t pid = 0;
    int tries;

    if (!find_program("litemusic-server", "LITEMUSIC_SERVER", ipc->path,
                      sizeof(ipc->path))) {
        return false;
    }
    fd = connect_server();
    if (fd < 0) {
        pid = spawn_server(ipc->path);
        if (pid < 0) {
            snprintf(ipc->err, sizeof(ipc->err), "server start: %s",
                     strerror(errno));
            return false;
        }
        for (tries = 0; tries < 120; tries++) {
            fd = connect_server();
            if (fd >= 0) {
                break;
            }
#ifdef _WIN32
            Sleep(25);
#else
            usleep(25000);
#endif
        }
    }
    if (fd < 0) {
        snprintf(ipc->err, sizeof(ipc->err),
                 "litemusic-server did not open port %d", SERVER_PORT);
        return false;
    }
    return ipc_attach_fd(ipc, fd, pid);
}

static bool find_daemon(char *out, size_t size)
{
    return find_program("litemusic-daemon", "LITEMUSIC_DAEMON", out, size);
}

#ifndef _WIN32
static bool ipc_start_daemon(Ipc *ipc)
{
    int to_child[2];
    int from_child[2];
    pid_t pid;
    Ring *ring;

    if (!find_daemon(ipc->path, sizeof(ipc->path))) {
        snprintf(ipc->err, sizeof(ipc->err),
                 "litemusic-server and litemusic-daemon were not found");
        return false;
    }
    if (pipe(to_child) != 0 || pipe(from_child) != 0) {
        snprintf(ipc->err, sizeof(ipc->err), "pipe: %s", strerror(errno));
        return false;
    }
    pid = fork();
    if (pid < 0) {
        snprintf(ipc->err, sizeof(ipc->err), "fork: %s", strerror(errno));
        close(to_child[0]);
        close(to_child[1]);
        close(from_child[0]);
        close(from_child[1]);
        return false;
    }
    if (pid == 0) {
        dup2(to_child[0], STDIN_FILENO);
        dup2(from_child[1], STDOUT_FILENO);
        close(to_child[0]);
        close(to_child[1]);
        close(from_child[0]);
        close(from_child[1]);
        execl(ipc->path, "litemusic-daemon", (char *)NULL);
        _exit(127);
    }
    close(to_child[0]);
    close(from_child[1]);
    ipc->pid = (int)pid;
    ipc->in_fd = to_child[1];
    ipc->out_fd = from_child[0];
    ipc->running = true;
    ipc->is_server = false;
    fcntl(ipc->in_fd, F_SETFL, fcntl(ipc->in_fd, F_GETFL) | O_NONBLOCK);

    ring = calloc(1, sizeof(*ring));
    if (ring == NULL) {
        ipc->running = false;
        close(ipc->in_fd);
        close(ipc->out_fd);
        return false;
    }
    pthread_mutex_init(&ring->lock, NULL);
    ipc->ring = ring;
    pthread_mutex_init(&ipc->lock, NULL);
    if (pthread_create(&ipc->thread, NULL, reader_main, ipc) != 0) {
        snprintf(ipc->err, sizeof(ipc->err), "cannot start the IPC reader");
        ipc_stop(ipc);
        return false;
    }
    return true;
}

#endif

static void *reader_main(void *arg)
{
    Ipc *ipc = arg;
    Ring *r = ipc->ring;
    char *buf = NULL;
    size_t cap = 0;
    size_t used = 0;

    for (;;) {
        char tmp[8192];
#ifdef _WIN32
        int n = recv((SOCKET)ipc->out_fd, tmp, (int)sizeof(tmp), 0);
        if (n <= 0) {
            if (n < 0 && WSAGetLastError() == WSAEINTR) {
                continue;
            }
            break;
        }
#else
        ssize_t n = read((int)ipc->out_fd, tmp, sizeof(tmp));
        if (n <= 0) {
            if (n < 0 && errno == EINTR) {
                continue;
            }
            break;
        }
#endif
        if (used + (size_t)n + 1 > cap) {
            size_t want = cap == 0 ? 65536 : cap * 2;
            char *nb;
            while (want < used + (size_t)n + 1) {
                want *= 2;
            }
            nb = realloc(buf, want);
            if (nb == NULL) {
                continue;
            }
            buf = nb;
            cap = want;
        }
        memcpy(buf + used, tmp, (size_t)n);
        used += (size_t)n;
        buf[used] = '\0';

        for (;;) {
            char *nl = memchr(buf, '\n', used);
            if (nl == NULL) {
                break;
            }
            *nl = '\0';
            if (nl != buf) {
                char *line = strdup(buf);
                pthread_mutex_lock(&r->lock);
                if (r->line[r->head] != NULL) {
                    free(r->line[r->head]);
                }
                r->line[r->head] = line;
                r->head = (r->head + 1) % RING;
                if (r->head == r->tail) {
                    r->tail = (r->tail + 1) % RING;
                }
                pthread_mutex_unlock(&r->lock);
            }
            used -= (size_t)(nl - buf) + 1;
            memmove(buf, nl + 1, used);
            buf[used] = '\0';
        }
    }
    free(buf);
    return NULL;
}

bool ipc_start(Ipc *ipc)
{
    memset(ipc, 0, sizeof(*ipc));
#ifdef _WIN32
    {
        static bool wsa_ready = false;
        if (!wsa_ready) {
            WSADATA wsa;
            if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
                snprintf(ipc->err, sizeof(ipc->err), "Winsock failed");
                return false;
            }
            wsa_ready = true;
        }
    }
#endif
    if (ipc_start_server(ipc)) {
        return true;
    }
#ifndef _WIN32
    return ipc_start_daemon(ipc);
#else
    return false;
#endif
}

void ipc_stop(Ipc *ipc)
{
    Ring *r = ipc->ring;

    if (!ipc->running) {
        return;
    }
    ipc_send(ipc, "{\"cmd\":\"quit\"}");
    ipc->running = false;
#ifdef _WIN32
    if (ipc->is_server) {
        shutdown((SOCKET)ipc->out_fd, SD_BOTH);
    }
    if (ipc->pid > 0) {
        HANDLE h = (HANDLE)ipc->pid;
        if (WaitForSingleObject(h, 1500) == WAIT_TIMEOUT) {
            (void)TerminateProcess(h, 0);
            (void)WaitForSingleObject(h, 500);
        }
        CloseHandle(h);
    }
    closesocket((SOCKET)ipc->out_fd);
#else
    if (ipc->is_server) {
        shutdown((int)ipc->out_fd, SHUT_RDWR);
    } else {
        close((int)ipc->in_fd);
    }
    if (ipc->pid > 0) {
        int status = 0;
        int i;
        for (i = 0; i < 150; i++) {
            pid_t got = waitpid((pid_t)ipc->pid, &status, WNOHANG);
            if (got != 0) {
                break;
            }
            usleep(10000);
        }
        if (i == 150) {
            kill((pid_t)ipc->pid, SIGTERM);
            waitpid((pid_t)ipc->pid, &status, 0);
        }
    }
    close((int)ipc->out_fd);
#endif
    if (r != NULL) {
        int j;
        pthread_mutex_lock(&r->lock);
        for (j = 0; j < RING; j++) {
            free(r->line[j]);
        }
        pthread_mutex_unlock(&r->lock);
        pthread_mutex_destroy(&r->lock);
        free(r);
        ipc->ring = NULL;
    }
    pthread_join(ipc->thread, NULL);
    pthread_mutex_destroy(&ipc->lock);
}

bool ipc_send(Ipc *ipc, const char *json)
{
    size_t len;
    size_t sent = 0;

    if (!ipc->running) {
        return false;
    }
    len = strlen(json);
    pthread_mutex_lock(&ipc->lock);
    while (sent < len) {
#ifdef _WIN32
        int n = send((SOCKET)ipc->in_fd, json + sent,
                     (int)(len - sent), 0);
        if (n <= 0) {
            if (n < 0 && WSAGetLastError() == WSAEINTR) {
                continue;
            }
            if (n < 0 && WSAGetLastError() == WSAEWOULDBLOCK) {
                Sleep(2);
                continue;
            }
            break;
        }
        sent += (size_t)n;
#else
        ssize_t n = write((int)ipc->in_fd, json + sent, len - sent);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN) {
                usleep(2000);
                continue;
            }
            break;
        }
        sent += (size_t)n;
#endif
    }
    if (sent == len) {
#ifdef _WIN32
        (void)send((SOCKET)ipc->in_fd, "\n", 1, 0);
#else
        ssize_t n;
        do {
            n = write((int)ipc->in_fd, "\n", 1);
        } while (n < 0 && errno == EINTR);
#endif
    }
    pthread_mutex_unlock(&ipc->lock);
    return sent == len;
}

char *ipc_poll(Ipc *ipc)
{
    Ring *r = ipc->ring;
    char *line = NULL;

    if (r == NULL) {
        return NULL;
    }
    pthread_mutex_lock(&r->lock);
    if (r->tail != r->head) {
        line = r->line[r->tail];
        r->line[r->tail] = NULL;
        r->tail = (r->tail + 1) % RING;
    }
    pthread_mutex_unlock(&r->lock);
    return line;
}

static void escape(const char *in, char *out, size_t size)
{
    size_t o = 0;
    const unsigned char *p = (const unsigned char *)in;

    if (in == NULL) {
        out[0] = '\0';
        return;
    }
    while (*p != '\0' && o + 8 < size) {
        switch (*p) {
        case '"':
        case '\\':
            out[o++] = '\\';
            out[o++] = (char)*p;
            break;
        case '\n':
            out[o++] = '\\';
            out[o++] = 'n';
            break;
        case '\r':
            out[o++] = '\\';
            out[o++] = 'r';
            break;
        case '\t':
            out[o++] = '\\';
            out[o++] = 't';
            break;
        default:
            if (*p < 0x20) {
                static const char hex[] = "0123456789abcdef";
                out[o++] = '\\';
                out[o++] = 'u';
                out[o++] = '0';
                out[o++] = '0';
                out[o++] = hex[*p >> 4];
                out[o++] = hex[*p & 0xF];
            } else {
                out[o++] = (char)*p;
            }
            break;
        }
        p++;
    }
    out[o] = '\0';
}

/* Feed seeds are complete queries, so the server answers without the
 * debounce wait that live typing needs. */
bool ipc_suggest(Ipc *ipc, const char *query)
{
    char q[1024];
    char cmd[1200];
    escape(query, q, sizeof(q));
    snprintf(cmd, sizeof(cmd),
             "{\"cmd\":\"suggest\",\"fast\":true,\"query\":\"%s\"}", q);
    return ipc_send(ipc, cmd);
}

bool ipc_search(Ipc *ipc, int id, const char *query)
{
    char q[1024];
    char cmd[1200];
    escape(query, q, sizeof(q));
    snprintf(cmd, sizeof(cmd), "{\"id\":%d,\"cmd\":\"search\",\"query\":\"%s\"}",
             id, q);
    return ipc_send(ipc, cmd);
}

static bool ipc_play_at(Ipc *ipc, const Track *t, int64_t start_ms, bool paused)
{
    char title[1024], artists[1024], album[1024], thumb[2048];
    char cmd[4096];
    escape(t->title, title, sizeof(title));
    escape(t->artists, artists, sizeof(artists));
    escape(t->album, album, sizeof(album));
    escape(t->thumb, thumb, sizeof(thumb));
    snprintf(cmd, sizeof(cmd),
             "{\"cmd\":\"play\",\"video_id\":\"%s\",\"track\":{"
             "\"video_id\":\"%s\",\"title\":\"%s\",\"artists\":\"%s\","
             "\"album\":\"%s\",\"thumbnail_url\":\"%s\",\"duration_ms\":%lld},"
             "\"start_ms\":%lld,\"paused\":%s}",
             t->video_id, t->video_id, title, artists, album, thumb,
             (long long)t->duration_ms, (long long)start_ms,
             paused ? "true" : "false");
    return ipc_send(ipc, cmd);
}

bool ipc_play(Ipc *ipc, const Track *t)
{
    return ipc_play_at(ipc, t, 0, false);
}

bool ipc_play_restore(Ipc *ipc, const Track *t, int64_t start_ms)
{
    return ipc_play_at(ipc, t, start_ms, true);
}

bool ipc_play_index(Ipc *ipc, int index)
{
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"play_index\",\"index\":%d}", index);
    return ipc_send(ipc, cmd);
}

bool ipc_toggle(Ipc *ipc) { return ipc_send(ipc, "{\"cmd\":\"toggle\"}"); }
bool ipc_next(Ipc *ipc) { return ipc_send(ipc, "{\"cmd\":\"next\"}"); }
bool ipc_prev(Ipc *ipc) { return ipc_send(ipc, "{\"cmd\":\"prev\"}"); }

bool ipc_seek(Ipc *ipc, int64_t ms)
{
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"seek\",\"position_ms\":%lld}",
             (long long)ms);
    return ipc_send(ipc, cmd);
}

bool ipc_volume(Ipc *ipc, int volume)
{
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"volume\",\"volume\":%d}", volume);
    return ipc_send(ipc, cmd);
}

bool ipc_dsp(Ipc *ipc, const Dsp *d)
{
    char cmd[512];
    snprintf(cmd, sizeof(cmd),
             "{\"cmd\":\"dsp\",\"bass_db\":%.2f,\"treble_db\":%.2f,"
             "\"gain_db\":%.2f,\"normalize\":%d,\"speed\":%.3f,"
             "\"pitch_semitones\":%d}",
             d->bass_db, d->treble_db, d->gain_db, d->normalize, d->speed,
             d->pitch_semitones);
    return ipc_send(ipc, cmd);
}

bool ipc_discord(Ipc *ipc, bool enabled, const char *client_id)
{
    char id[256];
    char cmd[512];

    escape(client_id, id, sizeof(id));
    snprintf(cmd, sizeof(cmd),
             "{\"cmd\":\"discord\",\"enabled\":%s,\"client_id\":\"%s\"}",
             enabled ? "true" : "false", id);
    return ipc_send(ipc, cmd);
}

bool ipc_state(Ipc *ipc) { return ipc_send(ipc, "{\"cmd\":\"state\"}"); }

bool ipc_download(Ipc *ipc, const Track *t)
{
    char video[128];
    char cmd[512];

    if (t == NULL || t->video_id[0] == '\0') {
        return false;
    }
    escape(t->video_id, video, sizeof(video));
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"download\",\"video_id\":\"%s\"}",
             video);
    return ipc_send(ipc, cmd);
}

bool ipc_lyrics(Ipc *ipc, const Track *t)
{
    char video[128], title[1024], artists[1024], album[1024];
    char cmd[4096];
    escape(t->video_id, video, sizeof(video));
    escape(t->title, title, sizeof(title));
    escape(t->artists, artists, sizeof(artists));
    escape(t->album, album, sizeof(album));
    snprintf(cmd, sizeof(cmd),
             "{\"cmd\":\"lyrics\",\"video_id\":\"%s\",\"title\":\"%s\","
             "\"artists\":\"%s\",\"album\":\"%s\",\"duration_ms\":%lld}",
             video, title, artists, album, (long long)t->duration_ms);
    return ipc_send(ipc, cmd);
}
