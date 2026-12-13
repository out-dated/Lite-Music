/*
 * queue.h - ordered list of tracks used as the play queue.
 *
 * Ownership: the queue owns every track it stores. lm_queue_free() frees
 * all tracks and the backing array. Values handed in through
 * lm_queue_push_owned() / lm_queue_push_copy() are copied into the queue,
 * so the caller keeps ownership of its own copy in the *_owned case only
 * when the call fails.
 *
 * Thread safety: none. In Phase 3 the queue is mutated only under the
 * player lock; the UI receives immutable snapshots.
 */
#ifndef LITEMUSIC_QUEUE_H
#define LITEMUSIC_QUEUE_H

#include <stddef.h>
#include "litemusic/track.h"

typedef struct lm_queue {
    lm_track *items; /* owned array of tracks */
    size_t count;
    size_t capacity;
} lm_queue;

void lm_queue_init(lm_queue *queue);
void lm_queue_free(lm_queue *queue);  /* frees all tracks and the array */
void lm_queue_clear(lm_queue *queue); /* keeps capacity for reuse */

/* Append a deep copy of track. Returns 0 on success. */
int lm_queue_push_copy(lm_queue *queue, const lm_track *track);

/* Append by moving track into the queue (track is reset to zero on success).
 * Returns 0 on success; on failure the caller still owns *track. */
int lm_queue_push_owned(lm_queue *queue, lm_track *track);

/* Remove item at index and move it into *out (which must be initialised).
 * The caller then owns *out. Returns 0 on success. */
int lm_queue_pop_owned(lm_queue *queue, size_t index, lm_track *out);

/* Remove item at index and free it. Returns 0 on success. */
int lm_queue_remove(lm_queue *queue, size_t index);

/* Borrowed pointer to the item, or NULL when index is out of range. */
const lm_track *lm_queue_at(const lm_queue *queue, size_t index);

/* Index after current, wrapping to 0 at the end; 0 for an empty queue.
 * The caller can test lm_queue_is_empty() to tell 0 from "no next". */
size_t lm_queue_next_index(const lm_queue *queue, size_t current);
size_t lm_queue_prev_index(const lm_queue *queue, size_t current);
int lm_queue_is_empty(const lm_queue *queue);

#endif /* LITEMUSIC_QUEUE_H */
