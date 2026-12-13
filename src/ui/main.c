/*
 * litemusic-ui - terminal UI for Lite-Music.
 *
 * Layout:
 *   header    title and the last status message
 *   results   search hits, arrow keys or j/k move, Enter plays
 *   now       current track, position bar, volume
 *   help      key list
 *   prompt    search input on '/'
 *
 * Threading: curses, the player and the innertube client all run on this one
 * thread. The engine reports events on its own thread; lm_player turns those
 * into flags and lm_player_tick() applies them here, so the UI never touches
 * network or engine state directly.
 *
 * Network calls (search, watch queue, stream resolve inside play) block the
 * UI for about a second; the status line shows what is running.
 */
#define _DARWIN_C_SOURCE
#define LM_ASK_SECONDS 15

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ncurses.h>

#include <time.h>

#include "litemusic/dsp.h"
#include "litemusic/innertube.h"
#include "litemusic/innertube_config.h"
#include "litemusic/local_resolver.h"
#include "litemusic/player.h"
#include "litemusic/player_engine.h"
#include "litemusic/search_suggest.h"
#include "litemusic/stream_resolver.h"
#include "litemusic/ytdlp.h"

typedef struct app {
    lm_innertube *client;
    lm_stream_resolver *resolver;
    lm_player_engine *engine;
    lm_player *player;
    lm_suggest *suggest;
    lm_suggest_result suggestions;
    lm_queue results;
    size_t selected;
    size_t top;
    char status[LM_ERR_BUF];
    char cache_dir[1024];
    int volume;

    int searching;
    char search_query[256];
    size_t search_len;
    int search_selected; /* -1 means "use the typed query" */
    size_t search_top;

    int dsp_open;
    lm_dsp_settings dsp;
    char dsp_path[1024];

    int running;
} app;

static void status_set(app *a, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    (void)vsnprintf(a->status, sizeof(a->status), fmt, ap);
    va_end(ap);
}

static void format_time(int64_t ms, char *buf, size_t size)
{
    long long total = ms / 1000;

    if (total < 0) {
        total = 0;
    }
    (void)snprintf(buf, size, "%lld:%02lld", total / 60, total % 60);
}

/* The worker is generation-guarded already, but matching the captured query
 * keeps the panel from ever drawing a result for an older input. */
static int suggestions_are_current(const app *a)
{
    return a->suggestions.query[0] == '\0'
               ? a->search_len == 0
               : strcmp(a->suggestions.query, a->search_query) == 0;
}

static size_t suggestion_count(const app *a)
{
    if (!suggestions_are_current(a)) {
        return 0;
    }
    return a->suggestions.query_count + a->suggestions.tracks.count;
}

static const lm_track *suggestion_track_at(const app *a, size_t index)
{
    if (index < a->suggestions.query_count) {
        return NULL;
    }
    return lm_queue_at(&a->suggestions.tracks,
                       index - a->suggestions.query_count);
}

static void search_begin(app *a)
{
    a->searching = 1;
    a->search_query[0] = '\0';
    a->search_len = 0;
    a->search_selected = -1;
    a->search_top = 0;
    lm_suggest_result_free(&a->suggestions);
    lm_suggest_result_init(&a->suggestions);
    lm_suggest_query(a->suggest, "");
    (void)curs_set(1);
}

static void search_end(app *a)
{
    a->searching = 0;
    a->search_selected = -1;
    a->search_top = 0;
    lm_suggest_query(a->suggest, "");
    lm_suggest_result_free(&a->suggestions);
    lm_suggest_result_init(&a->suggestions);
    (void)curs_set(0);
}

static void dsp_apply(app *a, const char *message)
{
    char err[LM_ERR_BUF] = "";

    lm_dsp_clamp(&a->dsp);
    if (lm_player_apply_dsp(a->player, &a->dsp, err) != LM_OK) {
        status_set(a, "Audio: %s", err);
        return;
    }
    if (lm_dsp_save(&a->dsp, a->dsp_path, err) != LM_OK) {
        status_set(a, "%s (not saved: %s)", message, err);
        return;
    }
    status_set(a, "%s", message);
}

/* Move a finished worker result into the panel. Never blocks: the worker
 * owns the network and the generation check keeps stale answers out. */
static void poll_suggestions(app *a)
{
    lm_suggest_result fresh;

    if (a->suggest == NULL) {
        return;
    }
    lm_suggest_result_init(&fresh);
    if (!lm_suggest_poll(a->suggest, &fresh)) {
        return;
    }
    lm_suggest_result_free(&a->suggestions);
    a->suggestions = fresh;
    if (a->search_selected >=
        (int)(a->suggestions.query_count + a->suggestions.tracks.count)) {
        a->search_selected = -1;
    }
}

static void draw_search_panel(app *a);
static void draw_dsp_panel(app *a);

static void draw_results(app *a, int top_row, int height)
{    int row;
    size_t i;

    for (row = 0; row < height; row++) {
        i = a->top + (size_t)row;
        (void)move(top_row + row, 0);
        (void)clrtoeol();
        if (i >= a->results.count) {
            continue;
        }
        const lm_track *t = lm_queue_at(&a->results, i);
        char line[512];
        char dur[16];
        format_time(t->duration_ms, dur, sizeof(dur));
        (void)snprintf(line, sizeof(line), "%c %-2zu %-60.60s %-30.30s %s",
                       i == a->selected ? '>' : ' ', i + 1,
                       t->title != NULL ? t->title : "(no title)",
                       t->artists != NULL ? t->artists : "", dur);
        if (i == a->selected) {
            attron(A_REVERSE);
        }
        (void)mvaddnstr(top_row + row, 1, line, COLS - 2);
        if (i == a->selected) {
            attroff(A_REVERSE);
        }
    }
}

static void draw(app *a)
{
    lm_player_state state;
    char err[LM_ERR_BUF];
    char pos[16];
    char dur[16];
    size_t count = 0;
    int rows;
    int bar_row;
    int bar_width;
    int filled = 0;
    int i;

    err[0] = '\0';
    lm_player_state_init(&state);
    (void)lm_player_snapshot(a->player, &state, NULL, &count, err);

    (void)erase();
    (void)mvaddnstr(0, 0, "Lite-Music  / live search   enter play   space pause   "
                          "n/p skip   s stop   a audio   +/- volume   q quit",
                    COLS - 1);

    rows = LINES - 7;
    if (rows < 1) {
        rows = 1;
    }
    draw_results(a, 2, rows);

    bar_row = rows + 3;
    (void)mvaddnstr(bar_row, 0, "Now: ", COLS - 1);
    if (state.current_track.video_id != NULL) {
        (void)mvaddnstr(bar_row, 5,
                        state.current_track.title != NULL
                            ? state.current_track.title
                            : state.current_track.video_id,
                        COLS - 6);
        format_time(state.position_ms, pos, sizeof(pos));
        format_time(state.duration_ms, dur, sizeof(dur));
        (void)mvprintw(bar_row + 1, 0, "%-10s %s / %s  queue %zu",
                       lm_playback_status_str(state.status), pos, dur, count);
        bar_width = COLS - 20;
        if (bar_width < 10) {
            bar_width = 10;
        }
        if (state.duration_ms > 0) {
            filled = (int)((state.position_ms * bar_width) / state.duration_ms);
            if (filled > bar_width) {
                filled = bar_width;
            }
        }
        (void)move(bar_row + 2, 0);
        (void)clrtoeol();
        for (i = 0; i < bar_width; i++) {
            (void)addch(i < filled ? '#' : '-');
        }
        (void)printw("  vol %d", state.volume);
    } else {
        (void)mvaddstr(bar_row + 1, 0, "idle - press / to search");
    }

    if (state.status == LM_PLAYBACK_ERROR) {
        (void)mvaddnstr(bar_row + 2, 0, state.error, COLS - 1);
    }
    if (a->status[0] != '\0') {
        (void)mvaddnstr(LINES - 2, 0, a->status, COLS - 1);
    }
    if (a->results.count > 0) {
        (void)mvprintw(LINES - 1, 0, "%zu results, %zu selected",
                       a->results.count, a->selected + 1);
    }
    if (a->searching) {
        draw_search_panel(a);
    } else if (a->dsp_open) {
        draw_dsp_panel(a);
    }
    (void)refresh();
    lm_player_state_free(&state);
}

static void keep_selection_visible(app *a, int height)
{
    if (a->selected < a->top) {
        a->top = a->selected;
    }
    if (a->selected >= a->top + (size_t)height) {
        a->top = a->selected - (size_t)height + 1;
    }
}

static void keep_search_selection_visible(app *a, int height)
{
    size_t total = suggestion_count(a);
    size_t selected;

    if (a->search_selected < 0 || total == 0 || height < 1) {
        a->search_top = 0;
        return;
    }
    selected = (size_t)a->search_selected;
    if (selected < a->search_top) {
        a->search_top = selected;
    }
    if (selected >= a->search_top + (size_t)height) {
        a->search_top = selected - (size_t)height + 1;
    }
    if (a->search_top >= total) {
        a->search_top = total - 1;
    }
}

/* Live related-query and track panel, drawn above the status line. */
static void draw_search_panel(app *a)
{
    int input_row = LINES - 5;
    int top;
    int list_row;
    int height;
    int row;
    size_t total;
    char line[512];

    if (input_row < 5) {
        input_row = 5;
    }
    top = input_row - 10;
    if (top < 1) {
        top = 1;
    }
    list_row = top + 2;
    height = input_row - list_row;
    if (height < 1) {
        height = 1;
    }
    keep_search_selection_visible(a, height);

    (void)mvaddnstr(top, 1,
                    "Live search   type for related queries and tracks   "
                    "Enter commit   Esc close",
                    COLS - 2);
    (void)mvhline(top + 1, 0, ACS_HLINE, COLS);

    total = suggestion_count(a);
    for (row = 0; row < height; row++) {
        size_t i = a->search_top + (size_t)row;
        (void)move(list_row + row, 0);
        (void)clrtoeol();
        if (i >= total) {
            continue;
        }
        if (i < a->suggestions.query_count) {
            const char *query = a->suggestions.queries[i];
            (void)snprintf(line, sizeof(line), "? %s",
                           query != NULL ? query : "");
        } else {
            const lm_track *track = suggestion_track_at(a, i);
            if (track == NULL) {
                continue;
            }
            (void)snprintf(line, sizeof(line), "> %s  %s",
                           track->title != NULL ? track->title : track->video_id,
                           track->artists != NULL ? track->artists : "");
        }
        if (a->search_selected == (int)i) {
            (void)attron(A_REVERSE);
        }
        (void)mvaddnstr(list_row + row, 1, line, COLS - 2);
        if (a->search_selected == (int)i) {
            (void)attroff(A_REVERSE);
        }
    }
    if (total == 0) {
        (void)mvaddnstr(list_row, 2,
                        a->search_len == 0
                            ? "Type to see live related searches"
                            : (suggestions_are_current(a)
                                   ? "No suggestions yet"
                                   : "Searching..."),
                        COLS - 3);
    }

    (void)move(input_row, 0);
    (void)clrtoeol();
    (void)mvaddstr(input_row, 1, "Search: ");
    (void)mvaddnstr(input_row, 9, a->search_query, COLS - 10);
    (void)move(input_row, 9 + (int)a->search_len);
    (void)refresh();
}

/* DSP popover: live values, presets, and the exact mpv af chain. */
static void draw_dsp_panel(app *a)
{
    char af[512];
    int top = LINES - 12;

    if (top < 1) {
        top = 1;
    }
    if (lm_dsp_build_af(&a->dsp, af, sizeof(af)) != 0) {
        af[0] = '\0';
    }
    (void)mvaddnstr(top, 1,
                    "Audio / DSP   non-blocking libmpv properties   "
                    "Esc or a closes",
                    COLS - 2);
    (void)mvhline(top + 1, 0, ACS_HLINE, COLS);
    (void)mvaddnstr(top + 2, 2,
                    "1 Neutral   2 Bass Boost   3 Vocal   4 Normalized   "
                    "0 Reset All",
                    COLS - 3);
    (void)mvprintw(top + 3, 2,
                   "Bass %+5.1f dB  [ ]      Gain %+5.1f dB  ; '      "
                   "Normalize %s  (m)",
                   a->dsp.bass_db, a->dsp.gain_db,
                   a->dsp.normalize ? "on " : "off");
    (void)mvprintw(top + 4, 2,
                   "Speed %.2fx  , .          Pitch %+d st  < >",
                   a->dsp.speed, a->dsp.pitch_semitones);
    (void)mvaddnstr(top + 5, 2, af[0] != '\0' ? af : "af: (neutral)",
                    COLS - 3);
    (void)refresh();
}

static void do_search(app *a, const char *query)
{
    char err[LM_ERR_BUF];
    lm_status st;

    err[0] = '\0';
    status_set(a, "Searching for \"%s\"...", query);
    draw(a);
    lm_queue_clear(&a->results);
    a->selected = 0;
    a->top = 0;
    st = lm_innertube_search(a->client, query, NULL, &a->results, NULL, err);
    if (st != LM_OK) {
        status_set(a, "Search failed: %s", err);
    } else if (a->results.count == 0) {
        status_set(a, "No results for \"%s\"", query);
    } else {
        status_set(a, "%zu results for \"%s\"", a->results.count, query);
    }
}

/* True when resolve failed because the video wants a login or bot check. */
static int needs_download(const char *err)
{
    return strstr(err, "LOGIN_REQUIRED") != NULL ||
           strstr(err, "Sign in") != NULL ||
           strstr(err, "not a bot") != NULL;
}

/* Ask for 15 seconds whether to download. No answer means yes. */
static int ask_download(app *a, const lm_track *track)
{
    const char *title = track->title != NULL ? track->title : track->video_id;
    time_t start = time(NULL);
    int remaining = LM_ASK_SECONDS;
    int ch;

    (void)a;
    while (remaining > 0) {
        (void)move(LINES - 3, 0);
        (void)clrtoeol();
        (void)mvprintw(LINES - 3, 0,
                       "Login needed. Download \"%.50s\" with yt-dlp? "
                       "[Y/n] %2ds", title, remaining);
        (void)refresh();
        ch = getch();
        if (ch == 'y' || ch == 'Y') {
            return 1;
        }
        if (ch == 'n' || ch == 'N') {
            return 0;
        }
        remaining = LM_ASK_SECONDS - (int)(time(NULL) - start);
    }
    (void)move(LINES - 3, 0);
    (void)clrtoeol();
    return 1;
}

/* Download one track with yt-dlp, remember the file, and retry playback. */
static lm_status play_from_download(app *a, const lm_track *track, size_t index,
                                    char err[LM_ERR_BUF])
{
    char *path = NULL;
    char derr[LM_ERR_BUF] = "";
    lm_status st;

    if (!lm_ytdlp_available()) {
        lm_err_set(err, "yt-dlp is not installed");
        return LM_ERR_NOT_FOUND;
    }
    status_set(a, "Downloading \"%s\"...",
               track->title != NULL ? track->title : track->video_id);
    draw(a);
    st = lm_ytdlp_download(track->video_id, a->cache_dir, &path, derr);
    if (st != LM_OK) {
        lm_err_set(err, "%s", derr);
        return st;
    }
    st = lm_local_resolver_cache(a->resolver, track->video_id, path);
    free(path);
    if (st != LM_OK) {
        lm_err_set(err, "cannot store the downloaded file");
        return st;
    }
    status_set(a, "Downloaded, playing from disk");
    return lm_player_play_index(a->player, index, err);
}

/* Fetch the automix queue for one track and start playing it. */
static void play_track(app *a, const lm_track *track)
{
    char playlist_id[64];
    char err[LM_ERR_BUF];
    lm_queue radio;
    lm_status st;

    err[0] = '\0';
    lm_queue_init(&radio);
    status_set(a, "Loading queue for \"%s\"...",
               track->title != NULL ? track->title : track->video_id);
    draw(a);
    (void)snprintf(playlist_id, sizeof(playlist_id), "RD%s", track->video_id);
    st = lm_innertube_watch_queue(a->client, track->video_id, playlist_id,
                                  &radio, err);
    if (st != LM_OK || radio.count == 0) {
        /* Fall back to the search results as the queue. */
        lm_queue_free(&radio);
        lm_queue_init(&radio);
        if (lm_queue_push_copy(&radio, track) != 0) {
            status_set(a, "Out of memory");
            return;
        }
        status_set(a, "Radio queue empty, playing one track");
    } else {
        status_set(a, "Queue loaded (%zu tracks)", radio.count);
    }

    st = lm_player_set_queue(a->player, &radio, err);
    if (st == LM_OK) {
        /* A few radio tracks can be refused by the player endpoint (login
         * or bot check). Try the next ones before giving up. */
        size_t i;
        size_t limit = radio.count < 5 ? radio.count : 5;
        for (i = 0; i < limit; i++) {
            const lm_track *next = lm_queue_at(&radio, i);

            st = lm_player_play_index(a->player, i, err);
            if (st == LM_OK) {
                break;
            }
            if (next == NULL || !needs_download(err)) {
                status_set(a, "Track %zu refused, trying the next one", i + 1);
                draw(a);
                continue;
            }
            /* A login or bot check. Ask, then download this song only. */
            if (!ask_download(a, next)) {
                status_set(a, "Download skipped");
                continue;
            }
            st = play_from_download(a, next, i, err);
            if (st == LM_OK) {
                break;
            }
            status_set(a, "Download failed: %s", err);
            draw(a);
        }
    }
    if (st != LM_OK) {
        status_set(a, "Play failed: %s", err);
    }
    lm_queue_free(&radio);
}

static void play_selected(app *a)
{
    const lm_track *track = lm_queue_at(&a->results, a->selected);

    if (track != NULL) {
        play_track(a, track);
    }
}

/* Enter in the live search panel: a selected related query searches, a
 * selected track plays, and otherwise the typed query is committed. */
static void commit_search(app *a)
{
    char query[256];
    lm_track track;
    int have_track = 0;

    query[0] = '\0';
    lm_track_init(&track);
    if (a->search_selected >= 0 && suggestions_are_current(a)) {
        size_t selected = (size_t)a->search_selected;
        size_t total = suggestion_count(a);

        if (selected < a->suggestions.query_count) {
            const char *text = a->suggestions.queries[selected];
            if (text != NULL) {
                (void)snprintf(query, sizeof(query), "%s", text);
            }
        } else if (selected < total) {
            const lm_track *hit = suggestion_track_at(a, selected);
            if (hit != NULL && lm_track_copy(&track, hit) == 0) {
                have_track = 1;
            }
        }
    }
    if (!have_track && query[0] == '\0') {
        (void)snprintf(query, sizeof(query), "%s", a->search_query);
    }
    search_end(a);
    if (have_track) {
        play_track(a, &track);
        lm_track_free(&track);
    } else if (query[0] != '\0') {
        do_search(a, query);
    }
}

static void search_move(app *a, int delta)
{
    size_t total = suggestion_count(a);
    int next;

    if (total == 0) {
        a->search_selected = -1;
        return;
    }
    if (a->search_selected < 0) {
        next = delta > 0 ? 0 : (int)total - 1;
    } else {
        next = a->search_selected + delta;
        if (next < 0) {
            next = (int)total - 1;
        } else if (next >= (int)total) {
            next = 0;
        }
    }
    a->search_selected = next;
}

static void update_search_query(app *a)
{
    a->search_selected = -1;
    a->search_top = 0;
    lm_suggest_query(a->suggest, a->search_query);
}

static void handle_search_key(app *a, int ch)
{
    if (ch == ERR) {
        return;
    }
    if (ch == 27) { /* Esc */
        search_end(a);
        status_set(a, "Search closed");
        return;
    }
    if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
        commit_search(a);
        return;
    }
    if (ch == KEY_UP) {
        search_move(a, -1);
        return;
    }
    if (ch == KEY_DOWN) {
        search_move(a, 1);
        return;
    }
    if (ch == KEY_PPAGE) {
        search_move(a, -5);
        return;
    }
    if (ch == KEY_NPAGE) {
        search_move(a, 5);
        return;
    }
    if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
        if (a->search_len > 0) {
            a->search_query[--a->search_len] = '\0';
            update_search_query(a);
        }
        return;
    }
    if (ch == 21) { /* Ctrl-U clears the input */
        a->search_len = 0;
        a->search_query[0] = '\0';
        update_search_query(a);
        return;
    }
    if (ch >= 32 && ch < 127 && isprint((unsigned char)ch) &&
        a->search_len + 1 < sizeof(a->search_query)) {
        a->search_query[a->search_len++] = (char)ch;
        a->search_query[a->search_len] = '\0';
        update_search_query(a);
    }
}

/* Returns 1 when the key was consumed by the audio popover. */
static int handle_dsp_key(app *a, int ch)
{
    char message[128];
    int preset;

    if (ch == 27 || ch == 'a' || ch == 'A') {
        a->dsp_open = 0;
        status_set(a, "Audio panel closed");
        return 1;
    }
    switch (ch) {
    case '0':
        lm_dsp_preset(&a->dsp, 0);
        dsp_apply(a, "Audio reset to neutral");
        return 1;
    case '1':
    case '2':
    case '3':
    case '4':
        preset = ch - '0';
        lm_dsp_preset(&a->dsp, preset);
        (void)snprintf(message, sizeof(message), "Audio preset: %s",
                       lm_dsp_preset_name(preset));
        dsp_apply(a, message);
        return 1;
    case 'm':
    case 'M':
        a->dsp.normalize = a->dsp.normalize ? 0 : 1;
        dsp_apply(a, a->dsp.normalize ? "Loudness normalization on"
                                      : "Loudness normalization off");
        return 1;
    case '[':
        a->dsp.bass_db -= 1.0;
        (void)snprintf(message, sizeof(message), "Bass %+.1f dB",
                       a->dsp.bass_db);
        dsp_apply(a, message);
        return 1;
    case ']':
        a->dsp.bass_db += 1.0;
        (void)snprintf(message, sizeof(message), "Bass %+.1f dB",
                       a->dsp.bass_db);
        dsp_apply(a, message);
        return 1;
    case ';':
        a->dsp.gain_db -= 1.0;
        (void)snprintf(message, sizeof(message), "Gain %+.1f dB",
                       a->dsp.gain_db);
        dsp_apply(a, message);
        return 1;
    case '\'':
        a->dsp.gain_db += 1.0;
        (void)snprintf(message, sizeof(message), "Gain %+.1f dB",
                       a->dsp.gain_db);
        dsp_apply(a, message);
        return 1;
    case ',':
        a->dsp.speed -= 0.05;
        (void)snprintf(message, sizeof(message), "Speed %.2fx", a->dsp.speed);
        dsp_apply(a, message);
        return 1;
    case '.':
        a->dsp.speed += 0.05;
        (void)snprintf(message, sizeof(message), "Speed %.2fx", a->dsp.speed);
        dsp_apply(a, message);
        return 1;
    case '<':
        a->dsp.pitch_semitones -= 1;
        (void)snprintf(message, sizeof(message), "Pitch %+d semitone(s)",
                       a->dsp.pitch_semitones);
        dsp_apply(a, message);
        return 1;
    case '>':
        a->dsp.pitch_semitones += 1;
        (void)snprintf(message, sizeof(message), "Pitch %+d semitone(s)",
                       a->dsp.pitch_semitones);
        dsp_apply(a, message);
        return 1;
    default:
        return 0;
    }
}

static int setup(app *a, const char *query)
{
    lm_innertube_config cfg;
    lm_status st;
    char err[LM_ERR_BUF] = "";

    /* The resolver needs the VR client for /player. Search and watch queue
     * use the music client, which returns music shelves. */
    if (lm_innertube_config_init_vr(&cfg) != LM_OK) {
        status_set(a, "Config: out of memory");
        return -1;
    }
    st = lm_stream_resolver_innertube_open(&a->resolver, &cfg, err);
    lm_innertube_config_free(&cfg);
    if (st != LM_OK) {
        status_set(a, "Resolver: %s", err);
        return -1;
    }
    {
        const char *home = getenv("HOME");
        (void)snprintf(a->cache_dir, sizeof(a->cache_dir),
                       "%s/.cache/litemusic/audio", home != NULL ? home : ".");
    }
    {
        /* Wrap the network resolver so downloaded files play from disk. */
        lm_stream_resolver *local = NULL;
        if (lm_local_resolver_open(&local, a->resolver, a->cache_dir, err) ==
            LM_OK) {
            a->resolver = local;
        } else {
            status_set(a, "Resolver: %s", err);
            return -1;
        }
    }

    if (lm_innertube_config_init(&cfg) != LM_OK) {
        status_set(a, "Config: out of memory");
        return -1;
    }
    st = lm_innertube_open(&a->client, &cfg, err);
    if (st != LM_OK) {
        lm_innertube_config_free(&cfg);
        status_set(a, "Client: %s", err);
        return -1;
    }
    /* The live search worker owns its own HTTP session and client, and the
     * config is deep copied before this call returns. */
    st = lm_suggest_open(&a->suggest, &cfg, err);
    lm_innertube_config_free(&cfg);
    if (st != LM_OK) {
        status_set(a, "Live search: %s", err);
        return -1;
    }
    st = lm_player_engine_mpv_create(&a->engine, NULL, err);
    if (st != LM_OK) {
        status_set(a, "Audio: %s", err);
        return -1;
    }
    st = lm_player_create(&a->player, a->engine, a->resolver, err);
    if (st != LM_OK) {
        status_set(a, "Player: %s", err);
        return -1;
    }

    /* Restore the audio profile and push it to mpv before anything plays. */
    lm_dsp_init(&a->dsp);
    {
        char *path = lm_dsp_default_path();
        if (path != NULL) {
            (void)snprintf(a->dsp_path, sizeof(a->dsp_path), "%s", path);
            free(path);
        } else {
            (void)snprintf(a->dsp_path, sizeof(a->dsp_path),
                           "%s/.config/litemusic/audio.conf",
                           getenv("HOME") != NULL ? getenv("HOME") : ".");
        }
    }
    {
        lm_status dsp_status = lm_dsp_load(&a->dsp, a->dsp_path, err);
        if (dsp_status != LM_OK && dsp_status != LM_ERR_NOT_FOUND) {
            status_set(a, "Audio settings: %s", err);
        }
        if (lm_player_apply_dsp(a->player, &a->dsp, err) != LM_OK) {
            status_set(a, "Audio: %s", err);
        }
    }
    a->volume = 60;
    (void)lm_player_set_volume(a->player, a->volume, err);
    if (query != NULL && query[0] != '\0') {
        do_search(a, query);
    } else {
        status_set(a, "Type a song and press Enter with /");
    }
    return 0;
}

static void teardown(app *a)
{
    char err[LM_ERR_BUF];

    err[0] = '\0';
    if (a->player != NULL) {
        (void)lm_player_stop(a->player, err);
    }
    /* Stop the engine's event thread before the player it calls back into
     * is destroyed. This is the lifetime rule from player.h. */
    if (a->engine != NULL) {
        lm_player_engine_free(a->engine);
        a->engine = NULL;
    }
    if (a->player != NULL) {
        lm_player_destroy(a->player);
        a->player = NULL;
    }
    if (a->suggest != NULL) {
        lm_suggest_close(a->suggest);
        a->suggest = NULL;
    }
    lm_suggest_result_free(&a->suggestions);
    if (a->resolver != NULL) {
        lm_stream_resolver_close(a->resolver);
        a->resolver = NULL;
    }
    if (a->client != NULL) {
        lm_innertube_close(a->client);
        a->client = NULL;
    }
    lm_queue_free(&a->results);
}

int main(int argc, char **argv)
{
    app a;
    char query[256] = "";
    const char *play_id = NULL;
    int rows;
    int ch;

    memset(&a, 0, sizeof(a));
    lm_queue_init(&a.results);
    if (argc > 2 && strcmp(argv[1], "--play") == 0) {
        play_id = argv[2];
    } else if (argc > 1) {
        int i;
        size_t used = 0;
        for (i = 1; i < argc && used < sizeof(query); i++) {
            used += (size_t)snprintf(query + used, sizeof(query) - used, "%s%s",
                                     i > 1 ? " " : "", argv[i]);
        }
    }

    (void)initscr();
    (void)cbreak();
    (void)noecho();
    (void)keypad(stdscr, TRUE);
    (void)curs_set(0);
    (void)timeout(250);

    if (setup(&a, play_id != NULL ? NULL : query) != 0) {
        draw(&a);
        (void)mvaddstr(LINES - 1, 0, "Press any key to exit");
        (void)refresh();
        (void)timeout(-1);
        (void)getch();
        (void)endwin();
        teardown(&a);
        return 1;
    }

    if (play_id != NULL) {
        lm_track track;
        lm_track_init(&track);
        if (lm_track_set_video_id(&track, play_id) == 0) {
            play_track(&a, &track);
        }
        lm_track_free(&track);
    }

    a.running = 1;
    while (a.running) {
        rows = LINES - 7;
        if (rows < 1) {
            rows = 1;
        }
        lm_player_tick(a.player);
        poll_suggestions(&a);
        draw(&a);
        ch = getch();

        /* Ctrl-C quits from any mode, including the live search input. */
        if (ch == 3) {
            a.running = 0;
            break;
        }
        if (a.searching) {
            handle_search_key(&a, ch);
            continue;
        }
        if (a.dsp_open && handle_dsp_key(&a, ch)) {
            continue;
        }
        switch (ch) {
        case ERR:
            break;
        case 'q':
            a.running = 0;
            break;
        case '/':
            search_begin(&a);
            status_set(&a, "Live search: type to see related queries and tracks");
            break;
        case '\n':
        case '\r':
        case KEY_ENTER:
            play_selected(&a);
            break;
        case KEY_UP:
        case 'k':
            if (a.selected > 0) {
                a.selected--;
            }
            break;
        case KEY_DOWN:
        case 'j':
            if (a.selected + 1 < a.results.count) {
                a.selected++;
            }
            break;
        case ' ':
            (void)lm_player_toggle(a.player, (char[LM_ERR_BUF]){""});
            break;
        case 'n':
            (void)lm_player_next(a.player, (char[LM_ERR_BUF]){""});
            break;
        case 'p':
            (void)lm_player_prev(a.player, (char[LM_ERR_BUF]){""});
            break;
        case 's':
            (void)lm_player_stop(a.player, (char[LM_ERR_BUF]){""});
            status_set(&a, "Stopped");
            break;
        case 'a':
        case 'A':
            a.dsp_open = 1;
            status_set(&a, "Audio / DSP: presets 1-4, 0 reset, m normalize, "
                           "Esc closes");
            break;
        case '+':
        case '=':
            a.volume += 5;
            if (a.volume > 100) {
                a.volume = 100;
            }
            (void)lm_player_set_volume(a.player, a.volume,
                                       (char[LM_ERR_BUF]){""});
            break;
        case '-':
            a.volume -= 5;
            if (a.volume < 0) {
                a.volume = 0;
            }
            (void)lm_player_set_volume(a.player, a.volume,
                                       (char[LM_ERR_BUF]){""});
            break;
        case KEY_RESIZE:
            break;
        default:
            break;
        }
        keep_selection_visible(&a, rows);
    }

    (void)endwin();
    teardown(&a);
    return 0;
}
