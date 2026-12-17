#include "litemusic/ytdlp.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "litemusic/util.h"

/* Return 1 when path is an executable regular file. */
static int is_executable(const char *path)
{
    struct stat st;

    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        return 0;
    }
    return access(path, X_OK) == 0;
}

/* Find yt-dlp and copy its path into out. Returns 1 when found. */
static int find_tool(char *out, size_t size)
{
    const char *env = getenv("LITEMUSIC_YTDLP");
    const char *path_env = getenv("PATH");
    const char *home = getenv("HOME");
    char candidate[1024];

    if (is_executable(env)) {
        (void)snprintf(out, size, "%s", env);
        return 1;
    }
    if (path_env != NULL) {
        const char *p = path_env;
        while (*p != '\0') {
            const char *end = strchr(p, ':');
            size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
            if (len > 0 && len + 8 < sizeof(candidate)) {
                (void)snprintf(candidate, sizeof(candidate), "%.*s/yt-dlp",
                               (int)len, p);
                if (is_executable(candidate)) {
                    (void)snprintf(out, size, "%s", candidate);
                    return 1;
                }
            }
            if (end == NULL) {
                break;
            }
            p = end + 1;
        }
    }
    if (home != NULL) {
        (void)snprintf(candidate, sizeof(candidate), "%s/.local/bin/yt-dlp",
                       home);
        if (is_executable(candidate)) {
            (void)snprintf(out, size, "%s", candidate);
            return 1;
        }
    }
    return 0;
}

/* Find ffmpeg and copy the folder that holds it into out. yt-dlp accepts a
 * folder path for --ffmpeg-location. Returns 1 when found. */
static int find_ffmpeg_dir(char *out, size_t size)
{
    static const char *const fixed[] = {
        "/opt/local/bin", "/opt/homebrew/bin", "/usr/local/bin", "/usr/bin",
    };
    const char *env = getenv("LITEMUSIC_FFMPEG");
    const char *path_env = getenv("PATH");
    char candidate[1024];
    size_t i;

    if (is_executable(env)) {
        (void)snprintf(out, size, "%s", env);
        return 1;
    }
    if (path_env != NULL) {
        const char *p = path_env;
        while (*p != '\0') {
            const char *end = strchr(p, ':');
            size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
            if (len > 0 && len + 9 < sizeof(candidate)) {
                (void)snprintf(candidate, sizeof(candidate), "%.*s/ffmpeg",
                               (int)len, p);
                if (is_executable(candidate)) {
                    (void)snprintf(out, size, "%.*s", (int)len, p);
                    return 1;
                }
            }
            if (end == NULL) {
                break;
            }
            p = end + 1;
        }
    }
    for (i = 0; i < sizeof(fixed) / sizeof(fixed[0]); i++) {
        (void)snprintf(candidate, sizeof(candidate), "%s/ffmpeg", fixed[i]);
        if (is_executable(candidate)) {
            (void)snprintf(out, size, "%s", fixed[i]);
            return 1;
        }
    }
    return 0;
}

/* Pick the fastest available runner once. The frozen binary unpacks for ~1.4s
 * per run; the Python module imports in ~0.4s and each resolve is ~2s. */
static char runner_tool[1024];
static int runner_module;   /* 1 when using python3 -m yt_dlp */
static int runner_found;
static int runner_probed;

static void probe_runner(void)
{
    if (runner_probed) {
        return;
    }
    runner_probed = 1;
    /* Find the yt-dlp binary directly. The frozen binary takes ~1.4s to
     * unpack per run, but it is safe to call from a multi-threaded daemon
     * (no fork+exec probe needed). */
    (void)find_tool(runner_tool, sizeof(runner_tool));
    if (runner_tool[0] != '\0') {
        runner_found = 1;
        runner_module = 0;
    }
}

static int runner_ok(char *out, size_t size)
{
    probe_runner();
    if (runner_found) {
        (void)snprintf(out, size, "%s", runner_tool);
    }
    return runner_found;
}

/* android_vr skips YouTube's JS challenge. formats=missing_pot still returns
 * a 130 kbps audio-only stream that plays fine, and the resolve is ~2s. */
#define LM_YTDLP_CLIENT_FAST \
    "youtube:player_client=android_vr;formats=missing_pot"
#define LM_YTDLP_CLIENT_SAFE "youtube:player_client=android_vr"

int lm_ytdlp_available(void)
{
    char tool[1024];
    return runner_ok(tool, sizeof(tool));
}

/* ------------------------------------------------------------------ */
/* Error classification                                                */
/* ------------------------------------------------------------------ */

lm_ytdlp_error_kind lm_ytdlp_error_kind_of(const char *message)
{
    if (message == NULL || message[0] == '\0') {
        return LM_YTDLP_ERR_TRANSIENT;
    }
    if (strstr(message, "Sign in to confirm") != NULL ||
        strstr(message, "not a bot") != NULL ||
        strstr(message, "LOGIN_REQUIRED") != NULL ||
        strstr(message, "Please sign in") != NULL) {
        return LM_YTDLP_ERR_LOGIN;
    }
    if (strstr(message, "age") != NULL &&
        strstr(message, "restrict") != NULL) {
        return LM_YTDLP_ERR_AGE;
    }
    if (strstr(message, "Private video") != NULL ||
        strstr(message, "unavailable") != NULL ||
        strstr(message, "removed by the uploader") != NULL ||
        strstr(message, "Video unavailable") != NULL) {
        return LM_YTDLP_ERR_MISSING;
    }
    return LM_YTDLP_ERR_TRANSIENT;
}

static lm_status run_extractor(const char *tool, const char *video_id,
                               const char *cookies_path, const char *client,
                               char **out_url, char err[LM_ERR_BUF])
{
    int out_fds[2];
    int err_fd = -1;
    char err_path[512];
    pid_t pid;
    int status;
    int failed = 0;
    char *url = NULL;
    char line[2048];
    char url_arg[256];
    int devnull;
    FILE *stream;

    if ((size_t)snprintf(url_arg, sizeof(url_arg),
                         "https://www.youtube.com/watch?v=%s", video_id) >=
        sizeof(url_arg)) {
        lm_err_set(err, "yt-dlp: video url is too long");
        return LM_ERR_INVALID_ARG;
    }

    /* Capture stderr to a temp file so we can classify LOGIN_REQUIRED etc. */
    {
        /* A unique name per call: several resolves run at the same time
         * (play, prefetch), and O_EXCL would fail for all but the first. */
        static unsigned long serial;
        unsigned long seq = __sync_fetch_and_add(&serial, 1);
        (void)snprintf(err_path, sizeof(err_path),
                       "/tmp/litemusic-ytderr-%ld-%lu.txt", (long)getpid(),
                       seq);
    }
    err_fd = open(err_path, O_RDWR | O_CREAT | O_EXCL, 0600);
    if (err_fd < 0) {
        err_fd = -1; /* fall back to /dev/null */
    }

    if (pipe(out_fds) != 0) {
        if (err_fd >= 0) {
            (void)close(err_fd);
            (void)unlink(err_path);
        }
        lm_err_set(err, "yt-dlp: cannot create a pipe: %s", strerror(errno));
        return LM_ERR_IO;
    }
    pid = fork();
    if (pid < 0) {
        (void)close(out_fds[0]);
        (void)close(out_fds[1]);
        if (err_fd >= 0) {
            (void)close(err_fd);
            (void)unlink(err_path);
        }
        lm_err_set(err, "yt-dlp: cannot start the program: %s",
                   strerror(errno));
        return LM_ERR_IO;
    }
    if (pid == 0) {
        char *args[24];
        int n = 0;

        args[n++] = (char *)tool;
        if (runner_module) {
            args[n++] = (char *)"-m";
            args[n++] = (char *)"yt_dlp";
        }
        args[n++] = (char *)"-q";
        args[n++] = (char *)"--no-warnings";
        args[n++] = (char *)"--no-playlist";
        args[n++] = (char *)"--no-check-formats";
        args[n++] = (char *)"--socket-timeout";
        args[n++] = (char *)"7";
        args[n++] = (char *)"--retries";
        args[n++] = (char *)"0";
        args[n++] = (char *)"-f";
        args[n++] = (char *)"bestaudio/best";
        args[n++] = (char *)"--get-url";
        if (client != NULL) {
            args[n++] = (char *)"--extractor-args";
            args[n++] = (char *)client;
        }
        if (cookies_path != NULL) {
            args[n++] = (char *)"--cookies";
            args[n++] = (char *)cookies_path;
        }
        args[n++] = url_arg;
        args[n] = NULL;

        (void)close(out_fds[0]);
        if (dup2(out_fds[1], STDOUT_FILENO) < 0) {
            _exit(127);
        }
        (void)close(out_fds[1]);
        if (err_fd >= 0) {
            (void)dup2(err_fd, STDERR_FILENO);
            (void)close(err_fd);
        } else {
            devnull = open("/dev/null", O_WRONLY);
            if (devnull >= 0) {
                (void)dup2(devnull, STDERR_FILENO);
                (void)close(devnull);
            }
        }
        execvp(tool, args);
        _exit(127);
    }
    (void)close(out_fds[1]);
    if (err_fd >= 0) {
        (void)close(err_fd);
    }

    stream = fdopen(out_fds[0], "r");
    if (stream == NULL) {
        (void)close(out_fds[0]);
        (void)waitpid(pid, &status, 0);
        if (err_fd >= 0) { /* err_fd already closed */ }
        (void)unlink(err_path);
        lm_err_set(err, "yt-dlp: cannot read the program output");
        return LM_ERR_IO;
    }
    while (fgets(line, sizeof(line), stream) != NULL) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        if (len > 0 && (failed || lm_str_replace(&url, line) != 0)) {
            failed = 1;
        }
    }
    (void)fclose(stream);
    if (waitpid(pid, &status, 0) < 0) {
        free(url);
        (void)unlink(err_path);
        lm_err_set(err, "yt-dlp: cannot wait for the program");
        return LM_ERR_IO;
    }

    /* Read the captured stderr for error classification. */
    {
        char stderr_buf[512] = "";
        if (err_path[0] != '\0') {
            FILE *ef = fopen(err_path, "r");
            if (ef != NULL) {
                size_t n = fread(stderr_buf, 1, sizeof(stderr_buf) - 1, ef);
                stderr_buf[n] = '\0';
                (void)fclose(ef);
            }
            (void)unlink(err_path);
        }
        if (failed) {
            free(url);
            lm_err_set(err, "yt-dlp: out of memory");
            return LM_ERR_NOMEM;
        }
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || url == NULL ||
            url[0] == '\0') {
            free(url);
            /* Trim stderr to the last meaningful line */
            {
                char *nl = strrchr(stderr_buf, '\n');
                const char *last = nl != NULL ? nl + 1 : stderr_buf;
                while (*last == ' ' || *last == '\t') last++;
                if (last[0] != '\0') {
                    lm_err_set(err, "%s", last);
                } else {
                    lm_err_set(err, "yt-dlp could not extract URL for %s",
                               video_id);
                }
            }
            return LM_ERR_HTTP;
        }
    }
    *out_url = url;
    return LM_OK;
}

lm_status lm_ytdlp_extract_url(const char *video_id, const char *cookies_path,
                               char **out_url, char err[LM_ERR_BUF])
{
    char tool[1024];
    size_t i;

    if (out_url == NULL || video_id == NULL) {
        lm_err_set(err, "yt-dlp: argument is NULL");
        return LM_ERR_INVALID_ARG;
    }
    *out_url = NULL;
    if (video_id[0] == '\0') {
        lm_err_set(err, "yt-dlp: invalid video id");
        return LM_ERR_INVALID_ARG;
    }
    for (i = 0; video_id[i] != '\0'; i++) {
        if (!isalnum((unsigned char)video_id[i]) && video_id[i] != '_' &&
            video_id[i] != '-') {
            lm_err_set(err, "yt-dlp: invalid video id");
            return LM_ERR_INVALID_ARG;
        }
    }
    if (!runner_ok(tool, sizeof(tool))) {
        lm_err_set(err, "yt-dlp is not installed");
        return LM_ERR_NOT_FOUND;
    }
    /* Fast client first. Falls back through safe, then default — but only
     * for transient problems. A bot-check or age wall fails the same way on
     * every client, so stop after the first attempt and say so. */
    {
        lm_status status =
            run_extractor(tool, video_id, cookies_path, LM_YTDLP_CLIENT_FAST,
                          out_url, err);
        if (status == LM_OK) {
            return LM_OK;
        }
        if (lm_ytdlp_error_kind_of(err) == LM_YTDLP_ERR_LOGIN ||
            lm_ytdlp_error_kind_of(err) == LM_YTDLP_ERR_AGE ||
            lm_ytdlp_error_kind_of(err) == LM_YTDLP_ERR_MISSING) {
            return status;
        }
    }
    {
        lm_status status =
            run_extractor(tool, video_id, cookies_path, LM_YTDLP_CLIENT_SAFE,
                          out_url, err);
        if (status == LM_OK) {
            return LM_OK;
        }
        if (lm_ytdlp_error_kind_of(err) == LM_YTDLP_ERR_LOGIN ||
            lm_ytdlp_error_kind_of(err) == LM_YTDLP_ERR_AGE ||
            lm_ytdlp_error_kind_of(err) == LM_YTDLP_ERR_MISSING) {
            return status;
        }
    }
    return run_extractor(tool, video_id, cookies_path, NULL, out_url, err);
}

lm_status lm_ytdlp_download_audio(const char *video_id, const char *dir,
                                  const char *cookies_path, char **out_path,
                                  char err[LM_ERR_BUF])
{
    int fds[2];
    pid_t pid;
    FILE *stream;
    int status;
    char tool[1024];
    char url_arg[256];
    char template_path[1400];
    char path[2048] = "";
    char ffmpeg_dir[1024] = "";
    int have_ffmpeg;
    int devnull;

    if (video_id == NULL || dir == NULL || out_path == NULL) {
        lm_err_set(err, "yt-dlp: argument is NULL");
        return LM_ERR_INVALID_ARG;
    }
    *out_path = NULL;
    for (size_t i = 0; video_id[i] != '\0'; i++) {
        if (!isalnum((unsigned char)video_id[i]) && video_id[i] != '_' &&
            video_id[i] != '-') {
            lm_err_set(err, "yt-dlp: invalid video id");
            return LM_ERR_INVALID_ARG;
        }
    }
    if (!runner_ok(tool, sizeof(tool))) {
        lm_err_set(err, "yt-dlp is not installed");
        return LM_ERR_NOT_FOUND;
    }
    if ((size_t)snprintf(template_path, sizeof(template_path),
                         "%s/%%(title)s.%%(ext)s", dir) >= sizeof(template_path) ||
        (size_t)snprintf(url_arg, sizeof(url_arg),
                         "https://www.youtube.com/watch?v=%s", video_id) >=
            sizeof(url_arg)) {
        lm_err_set(err, "yt-dlp: download path is too long");
        return LM_ERR_INVALID_ARG;
    }
    /* yt-dlp needs ffmpeg to make an mp3. Without it, keep the native audio
     * file instead of failing the download. */
    have_ffmpeg = find_ffmpeg_dir(ffmpeg_dir, sizeof(ffmpeg_dir));
    if (pipe(fds) != 0) {
        lm_err_set(err, "yt-dlp: cannot create a pipe: %s", strerror(errno));
        return LM_ERR_IO;
    }
    pid = fork();
    if (pid < 0) {
        (void)close(fds[0]);
        (void)close(fds[1]);
        lm_err_set(err, "yt-dlp: cannot start the program: %s",
                   strerror(errno));
        return LM_ERR_IO;
    }
    if (pid == 0) {
        char *args[24];
        int n = 0;

        args[n++] = (char *)tool;
        if (runner_module) {
            args[n++] = (char *)"-m";
            args[n++] = (char *)"yt_dlp";
        }
        args[n++] = (char *)"-q";
        args[n++] = (char *)"--no-warnings";
        args[n++] = (char *)"--no-playlist";
        args[n++] = (char *)"-f";
        args[n++] = (char *)"bestaudio/best";
        if (have_ffmpeg) {
            args[n++] = (char *)"-x";
            args[n++] = (char *)"--audio-format";
            args[n++] = (char *)"mp3";
            args[n++] = (char *)"--audio-quality";
            args[n++] = (char *)"0";
            args[n++] = (char *)"--ffmpeg-location";
            args[n++] = ffmpeg_dir;
        }
        args[n++] = (char *)"--print";
        args[n++] = (char *)"after_move:filepath";
        args[n++] = (char *)"-o";
        args[n++] = template_path;
        if (cookies_path != NULL) {
            args[n++] = (char *)"--cookies";
            args[n++] = (char *)cookies_path;
        }
        args[n++] = url_arg;
        args[n] = NULL;
        (void)close(fds[0]);
        if (dup2(fds[1], STDOUT_FILENO) < 0) {
            _exit(127);
        }
        (void)close(fds[1]);
        devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            (void)dup2(devnull, STDERR_FILENO);
            (void)close(devnull);
        }
        execvp(tool, args);
        _exit(127);
    }

    (void)close(fds[1]);
    stream = fdopen(fds[0], "r");
    if (stream == NULL) {
        (void)close(fds[0]);
        (void)waitpid(pid, &status, 0);
        lm_err_set(err, "yt-dlp: cannot read the program output");
        return LM_ERR_IO;
    }
    while (fgets(path, sizeof(path), stream) != NULL) {
    }
    (void)fclose(stream);
    if (waitpid(pid, &status, 0) < 0) {
        lm_err_set(err, "yt-dlp: cannot wait for the program");
        return LM_ERR_IO;
    }
    size_t len = strlen(path);
    while (len > 0 && (path[len - 1] == '\n' || path[len - 1] == '\r')) {
        path[--len] = '\0';
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || len == 0) {
        lm_err_set(err, "yt-dlp could not download %s", video_id);
        return LM_ERR_HTTP;
    }
    if (lm_str_replace(out_path, path) != 0) {
        lm_err_set(err, "yt-dlp: out of memory");
        return LM_ERR_NOMEM;
    }
    return LM_OK;
}

lm_status lm_ytdlp_download(const char *video_id, const char *cache_dir,
                            char **out_path, char err[LM_ERR_BUF])
{
    (void)cache_dir;
    return lm_ytdlp_extract_url(video_id, NULL, out_path, err);
}

lm_status lm_ytdlp_cached_path(const char *video_id, const char *cache_dir,
                               char **out_path)
{
    (void)cache_dir;
    char err[LM_ERR_BUF];
    return lm_ytdlp_extract_url(video_id, NULL, out_path, err);
}
