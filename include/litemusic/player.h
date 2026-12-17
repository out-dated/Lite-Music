/*
 * player.h - queue playback controller.
 *
 * Owns the queue, the current index and a thread safe snapshot of the state.
 * It uses injected interfaces:
 *   - lm_stream_resolver turns a track into an audio URL,
 *   - lm_player_engine plays that URL.
 * The player owns neither; the caller creates and frees them.
 *
 * Lifetime: stop the engine (or free it) before lm_player_destroy(), so its
 * event thread cannot call back into a freed player. Destroy the player
 * before destroying the resolver.
 *
 * Threading: every public call takes the player mutex. Call
 * lm_player_tick() from one UI/CLI thread at about 4 Hz to update the
 * position and to advance the queue when a track ends. The engine listener
 * only sets flags, so it never blocks on the network.
 *
 * End of queue: playback stops at the last track. next() and prev() wrap,
 * but a natural end of the last track does not.
 */
#ifndef LITEMUSIC_PLAYER_H
#define LITEMUSIC_PLAYER_H

#include <stddef.h>
#include <stdint.h>

#include "litemusic/dsp.h"
#include "litemusic/player_engine.h"
#include "litemusic/player_state.h"
#include "litemusic/queue.h"
#include "litemusic/status.h"
#include "litemusic/stream_resolver.h"

typedef struct lm_player lm_player;

/* Create a controller. engine and resolver must outlive the player. */
lm_status lm_player_create(lm_player **out, lm_player_engine *engine,
                           lm_stream_resolver *resolver, char err[LM_ERR_BUF]);

/* Free the queue, stream and state. The caller must have stopped or freed
 * the engine first, and must free the resolver after this call. */
void lm_player_destroy(lm_player *player);

/* Replace the queue with a deep copy. Stops current playback and resets the
 * index. Returns LM_OK, LM_ERR_NOMEM or LM_ERR_INVALID_ARG. */
lm_status lm_player_set_queue(lm_player *player, const lm_queue *tracks,
                              char err[LM_ERR_BUF]);

/* Swap in a fuller queue (for example a radio queue that arrived after the
 * song started) without touching playback. The current track is found by
 * video id, so the playing position and stream stay intact. */
lm_status lm_player_replace_queue(lm_player *player, const lm_queue *tracks,
                                  char err[LM_ERR_BUF]);

/* Resolve and start the track at index (no wrap). */
lm_status lm_player_play_index(lm_player *player, size_t index,
                               char err[LM_ERR_BUF]);

/* Async split of play_index: select a track and mark it LOADING without
 * touching the network. The caller resolves the URL on a worker thread,
 * then calls lm_player_begin_url once it is ready. If a newer begin_index
 * moved to another track, begin_url does nothing and returns LM_ERR_STATE. */
lm_status lm_player_begin_index(lm_player *player, size_t index,
                                char err[LM_ERR_BUF]);
lm_status lm_player_begin_url(lm_player *player, size_t index,
                              const char *video_id, const lm_stream *stream,
                              char err[LM_ERR_BUF]);
/* Like begin_url, but chooses the start state. paused=1 loads without sound
 * (for a restored song), paused=0 always plays. */
lm_status lm_player_begin_url_paused(lm_player *player, size_t index,
                                     const char *video_id,
                                     const lm_stream *stream, int paused,
                                     char err[LM_ERR_BUF]);

/* Start or resume. Starts track 0 when nothing is loaded yet. */
lm_status lm_player_play(lm_player *player, char err[LM_ERR_BUF]);
lm_status lm_player_pause(lm_player *player, char err[LM_ERR_BUF]);
lm_status lm_player_toggle(lm_player *player, char err[LM_ERR_BUF]);

/* Skip with wrap around. */
lm_status lm_player_next(lm_player *player, char err[LM_ERR_BUF]);
lm_status lm_player_prev(lm_player *player, char err[LM_ERR_BUF]);

/* Pause and move the position to 0. The current track stays loaded. */
lm_status lm_player_stop(lm_player *player, char err[LM_ERR_BUF]);

/* Seek is clamped to [0, duration] when the duration is known. */
lm_status lm_player_seek(lm_player *player, int64_t position_ms,
                         char err[LM_ERR_BUF]);

/* Volume is clamped to 0..100. */
lm_status lm_player_set_volume(lm_player *player, int volume,
                               char err[LM_ERR_BUF]);

/* Apply bass, gain, normalization and pitch as the engine "af" chain and
 * speed as the "speed" property. Settings are clamped first. */
lm_status lm_player_apply_dsp(lm_player *player, const lm_dsp_settings *dsp,
                              char err[LM_ERR_BUF]);

/* Process engine events and refresh position/duration. */
void lm_player_tick(lm_player *player);

/* Copy the current state into out (out must be initialised; its current
 * track is replaced). index and queue_count may be NULL. */
lm_status lm_player_snapshot(lm_player *player, lm_player_state *out,
                             size_t *index, size_t *queue_count,
                             char err[LM_ERR_BUF]);

#endif /* LITEMUSIC_PLAYER_H */
