#include "litemusic/ytdlp.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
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

int lm_ytdlp_available(void)
{
    char tool[1024];
    return find_tool(tool, sizeof(tool));
}

static lm_status run_extractor(const char *tool, const char *video_id,
                               const char *cookies_path, const char *client,
                               char **out_url, char err[LM_ERR_BUF])
{
    int fds[2];
    pid_t pid;
    FILE *stream;
    int status;
    int failed = 0;
    char *url = NULL;
    char line[2048];
    char url_arg[256];
    int devnull;

    if ((size_t)snprintf(url_arg, sizeof(url_arg),
                         "https://www.youtube.com/watch?v=%s", video_id) >=
        sizeof(url_arg)) {
        lm_err_set(err, "yt-dlp: video url is too long");
        return LM_ERR_INVALID_ARG;
    }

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
        /* Child: stdout is the pipe, stderr is discarded. */
        char *const args[] = {
            (char *)tool,
            "-q", "--no-warnings", "--no-playlist",
            "-f", "bestaudio/best",
            "--get-url",
            client != NULL ? "--extractor-args" : NULL,
            client != NULL ? (char *)client : NULL,
            cookies_path != NULL ? "--cookies" : NULL,
            cookies_path != NULL ? cookies_path : NULL,
            url_arg,
            NULL
        };
        int arg_idx = 0;
        char *filtered_args[32];
        for (int i = 0; args[i] != NULL && arg_idx < 31; i++) {
            if (args[i] != NULL) {
                filtered_args[arg_idx++] = args[i];
            }
        }
        filtered_args[arg_idx] = NULL;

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
        execvp(tool, filtered_args);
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
    while (fgets(line, sizeof(line), stream) != NULL) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        if (len > 0 &&
            (failed || lm_str_replace(&url, line) != 0)) {
            failed = 1;
        }
    }
    (void)fclose(stream);
    if (waitpid(pid, &status, 0) < 0) {
        free(url);
        lm_err_set(err, "yt-dlp: cannot wait for the program");
        return LM_ERR_IO;
    }
    if (failed) {
        free(url);
        lm_err_set(err, "yt-dlp: out of memory");
        return LM_ERR_NOMEM;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || url == NULL ||
        url[0] == '\0') {
        free(url);
        lm_err_set(err, "yt-dlp could not extract URL for %s", video_id);
        return LM_ERR_HTTP;
    }
    *out_url = url;
    return LM_OK;
}

/* Extract the direct audio stream URL for video_id using yt-dlp.
 * Does NOT download any audio content. Returns the URL in out_url (new string). */
lm_status lm_ytdlp_extract_url(const char *video_id, const char *cookies_path,
                               char **out_url, char err[LM_ERR_BUF])
{
    char tool[1024];

    if (out_url == NULL || video_id == NULL) {
        lm_err_set(err, "yt-dlp: argument is NULL");
        return LM_ERR_INVALID_ARG;
    }
    *out_url = NULL;

    /* Validate video ID (YouTube format) */
    size_t i;
    if (video_id[0] == '\0') {
        lm_err_set(err, "yt-dlp: invalid video id");
        return LM_ERR_INVALID_ARG;
    }
    for (i = 0; video_id[i] != '\0'; i++) {
        if (!isalnum((unsigned char)video_id[i]) && video_id[i] != '_' && video_id[i] != '-') {
            lm_err_set(err, "yt-dlp: invalid video id");
            return LM_ERR_INVALID_ARG;
        }
    }

    if (!find_tool(tool, sizeof(tool))) {
        lm_err_set(err, "yt-dlp is not installed");
        return LM_ERR_NOT_FOUND;
    }

    /* The TV embedded client answers fast. If YouTube rejects it, retry with
     * the default clients, which are slower but are the best fallback. */
    if (run_extractor(tool, video_id, cookies_path,
                      "youtube:player_client=tv_embedded", out_url,
                      err) == LM_OK) {
        return LM_OK;
    }
    return run_extractor(tool, video_id, cookies_path, NULL, out_url, err);
}

/* Download the audio of one video into dir. This is the only place that
 * writes media files; the streaming path never calls it. */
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
    if (!find_tool(tool, sizeof(tool))) {
        lm_err_set(err, "yt-dlp is not installed");
        return LM_ERR_NOT_FOUND;
    }
    /* The saved file takes the song title from the video metadata. */
    if ((size_t)snprintf(template_path, sizeof(template_path),
                         "%s/%%(title)s.%%(ext)s", dir) >= sizeof(template_path) ||
        (size_t)snprintf(url_arg, sizeof(url_arg),
                         "https://www.youtube.com/watch?v=%s", video_id) >=
            sizeof(url_arg)) {
        lm_err_set(err, "yt-dlp: download path is too long");
        return LM_ERR_INVALID_ARG;
    }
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
        char *const args[] = {
            (char *)tool,
            "-q", "--no-warnings", "--no-playlist",
            "-f", "bestaudio/best",
            "-x", "--audio-format", "mp3", "--audio-quality", "0",
            "--print", "after_move:filepath",
            "-o", template_path,
            cookies_path != NULL ? "--cookies" : NULL,
            cookies_path != NULL ? (char *)cookies_path : NULL,
            url_arg,
            NULL
        };
        char *filtered[24];
        int n = 0;
        for (int i = 0; args[i] != NULL && n < 23; i++) {
            filtered[n++] = args[i];
        }
        filtered[n] = NULL;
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
        execvp(tool, filtered);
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
        /* keep the last non-empty line */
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

/* For backward compatibility - now extracts URL instead of downloading.
 * The caller must stream the URL directly. */
lm_status lm_ytdlp_download(const char *video_id, const char *cache_dir,
                            char **out_path, char err[LM_ERR_BUF])
{
    (void)cache_dir;
    return lm_ytdlp_extract_url(video_id, NULL, out_path, err);
}

/* Find cached URL file - kept for API compatibility but now extracts fresh URL */
lm_status lm_ytdlp_cached_path(const char *video_id, const char *cache_dir,
                               char **out_path)
{
    (void)cache_dir;
    char err[LM_ERR_BUF];
    return lm_ytdlp_extract_url(video_id, NULL, out_path, err);
}