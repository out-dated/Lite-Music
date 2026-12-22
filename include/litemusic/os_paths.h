/*
 * os_paths.h - where the app keeps its files on each system.
 *
 * macOS:  ~/Library/Application Support/LiteMusic, ~/Library/Caches/LiteMusic,
 *         ~/.config/litemusic
 * Windows: %APPDATA%\LiteMusic, %LOCALAPPDATA%\LiteMusic
 */
#ifndef LITEMUSIC_OS_PATHS_H
#define LITEMUSIC_OS_PATHS_H

#include <stddef.h>

/* Folder that holds the running program. */
void lm_os_exe_dir(char *out, size_t size);

/* User data folder (settings, playlists, history, covers index). */
void lm_os_app_data(char *out, size_t size);

/* Cache folder (covers, audio cache). */
void lm_os_cache(char *out, size_t size);

/* Config folder (theme, background.conf, audio.conf, discord.json). */
void lm_os_config(char *out, size_t size);

/* Server cache folder (audio cache, lyrics, stream URLs).
 * macOS: ~/.cache/litemusic, Windows: %LOCALAPPDATA%\LiteMusic\cache */
void lm_os_server_cache(char *out, size_t size);

/* User home folder. */
void lm_os_home(char *out, size_t size);

/* Create one folder. Missing parents are ignored. */
void lm_os_mkdir(const char *path);

/* Create a folder and every parent folder it needs. */
void lm_os_mkdirs(const char *path);

#endif
