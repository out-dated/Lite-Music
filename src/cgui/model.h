/*
 * model.h - the daemon's events turned into the few things the UI shows.
 */
#ifndef LM_MODEL_H
#define LM_MODEL_H

#include "ipc.h"
#include "lm.h"

#define LM_QUEUE_MAX 500
#define LM_FAV_MAX 400
#define LM_HISTORY_MAX 60
#define LM_SUGGEST_MAX 8
#define LM_LYRIC_MAX 180
#define LM_FEED_MAX 600
#define LM_FEED_SEEDS 256
#define LM_FEED_SEED_LEN 150
#define LM_PLAYLIST_MAX 32
#define LM_PLAYLIST_TRACKS 80

/* Sleep timer state lives in the model so every view can show it. */
typedef struct LyricLine {
    int64_t t;
    char text[320];
} LyricLine;

typedef struct Playlist {
    char name[64];
    Track tracks[LM_PLAYLIST_TRACKS];
    int track_count;
} Playlist;

typedef struct Model {
    Track results[LM_MAX_TRACKS];
    int result_count;
    Track queue[LM_QUEUE_MAX];
    int queue_len;
    Track favorites[LM_FAV_MAX];
    int favorite_count;
    Track history[LM_HISTORY_MAX];
    int history_count;
    Playlist *playlists;
    int playlist_count;
    int playlist_cap;
    Track current;
    bool has_current;


    PlaybackStatus status;
    int64_t position_ms;
    int64_t duration_ms;
    int volume;
    int index;
    int daemon_queue_count;
    Dsp dsp;
    bool discord_enabled;
    bool discord_connected;
    char discord_client_id[64];

    char query[LM_QUERY];
    int search_id;
    bool searching;
    char suggestions[LM_SUGGEST_MAX][128];
    int suggestion_count;

    Track feed[LM_FEED_MAX];
    bool feed_personal[LM_FEED_MAX];
    int feed_count;
    char feed_queue[LM_FEED_SEEDS][LM_FEED_SEED_LEN];
    bool feed_queue_personal[LM_FEED_SEEDS];
    int feed_queue_count;
    char feed_seen[LM_FEED_SEEDS][LM_FEED_SEED_LEN];
    int feed_seen_count;
    char feed_pending[LM_FEED_SEED_LEN];
    bool feed_pending_personal;
    double feed_pending_at;
    double feed_backoff;
    bool feed_loading;

    char status_msg[256];
    char error[256];
    double status_time;
    /* One-shot message shown as a toast (download started or finished). */
    char notice[256];
    bool notice_new;
    double snapshot_time;
    double now;

    LyricLine lyrics[LM_LYRIC_MAX];
    int lyric_count;
    bool lyrics_synced;
    bool lyrics_loading;
    bool lyrics_found;
    char lyrics_for[LM_VIDEO_ID];
    char lyrics_source[64];

    bool ready;
    bool online;
    bool changed_track;

    /* Saved playback session (last song, spot and volume). */
    int saved_volume;
    bool restore_pending;
    bool restore_waiting;
    int64_t restore_ms;
    double restore_sent_at;
} Model;

void model_init(Model *m);
void model_free(Model *m);

void model_apply(Model *m, const char *line);
void model_tick(Model *m, double now);
/* Apply all waiting server lines. Returns how many lines were applied. */
int model_drain(Model *m, Ipc *ipc);

int64_t model_position(const Model *m);
void model_search(Model *m, Ipc *ipc, const char *query);
void model_play(Model *m, Ipc *ipc, const Track *track);
void model_restore_session(Model *m, Ipc *ipc);
void model_save_session(Model *m);
void model_play_index(Model *m, Ipc *ipc, int index);
void model_toggle(Model *m, Ipc *ipc);
void model_next(Model *m, Ipc *ipc);
void model_prev(Model *m, Ipc *ipc);
void model_seek(Model *m, Ipc *ipc, int64_t ms);
void model_volume(Model *m, Ipc *ipc, int volume);
void model_dsp(Model *m, Ipc *ipc);
void model_lyrics(Model *m, Ipc *ipc, const Track *track);
void model_download(Model *m, Ipc *ipc, const Track *track);
void model_feed_pump(Model *m, Ipc *ipc);
/* Keep the songs already in the feed and fetch fresh suggestions. */
void model_refresh_feed(Model *m);
void model_reset_feed(Model *m);
int model_lyric_at(const Model *m);

void model_favorite(Model *m, const Track *track);
bool model_is_favorite(const Model *m, const char *video_id);
int model_create_playlist(Model *m, const char *name);
bool model_playlist_add(Model *m, int playlist, const Track *track);
void model_playlist_remove(Model *m, int playlist, int track_index);
void model_playlist_delete(Model *m, int playlist);
void model_clear_history(Model *m);
const char *model_status_text(const Model *m);

#endif
