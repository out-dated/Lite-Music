#include "litemusic/queue.h"

#include <stdlib.h>
#include <string.h>

#define LM_QUEUE_MIN_CAP 8

void lm_queue_init(lm_queue *queue)
{
    if (queue == NULL) {
        return;
    }
    queue->items = NULL;
    queue->count = 0;
    queue->capacity = 0;
}

void lm_queue_free(lm_queue *queue)
{
    size_t i;

    if (queue == NULL) {
        return;
    }
    for (i = 0; i < queue->count; i++) {
        lm_track_free(&queue->items[i]);
    }
    free(queue->items);
    lm_queue_init(queue);
}

void lm_queue_clear(lm_queue *queue)
{
    size_t i;

    if (queue == NULL) {
        return;
    }
    for (i = 0; i < queue->count; i++) {
        lm_track_free(&queue->items[i]);
    }
    queue->count = 0;
}

static int lm_queue_reserve(lm_queue *queue, size_t needed)
{
    size_t cap;
    lm_track *items;

    if (needed <= queue->capacity) {
        return 0;
    }
    cap = queue->capacity == 0 ? LM_QUEUE_MIN_CAP : queue->capacity;
    while (cap < needed) {
        if (cap > (size_t)-1 / 2) {
            return -1;
        }
        cap *= 2;
    }
    items = realloc(queue->items, cap * sizeof(*items));
    if (items == NULL) {
        return -1;
    }
    queue->items = items;
    queue->capacity = cap;
    return 0;
}

int lm_queue_push_copy(lm_queue *queue, const lm_track *track)
{
    lm_track copy;

    if (queue == NULL || track == NULL) {
        return -1;
    }
    lm_track_init(&copy);
    if (lm_track_copy(&copy, track) != 0) {
        return -1;
    }
    if (lm_queue_push_owned(queue, &copy) != 0) {
        lm_track_free(&copy);
        return -1;
    }
    return 0;
}

int lm_queue_push_owned(lm_queue *queue, lm_track *track)
{
    if (queue == NULL || track == NULL) {
        return -1;
    }
    if (lm_queue_reserve(queue, queue->count + 1) != 0) {
        return -1;
    }
    queue->items[queue->count++] = *track;
    lm_track_init(track); /* ownership moved into the queue */
    return 0;
}

int lm_queue_pop_owned(lm_queue *queue, size_t index, lm_track *out)
{
    if (queue == NULL || out == NULL || index >= queue->count) {
        return -1;
    }
    *out = queue->items[index];
    memmove(&queue->items[index], &queue->items[index + 1],
            (queue->count - index - 1) * sizeof(*queue->items));
    queue->count--;
    lm_track_init(&queue->items[queue->count]);
    return 0;
}

int lm_queue_remove(lm_queue *queue, size_t index)
{
    lm_track removed;

    if (queue == NULL || index >= queue->count) {
        return -1;
    }
    lm_track_init(&removed);
    if (lm_queue_pop_owned(queue, index, &removed) != 0) {
        return -1;
    }
    lm_track_free(&removed);
    return 0;
}

const lm_track *lm_queue_at(const lm_queue *queue, size_t index)
{
    if (queue == NULL || index >= queue->count) {
        return NULL;
    }
    return &queue->items[index];
}

int lm_queue_is_empty(const lm_queue *queue)
{
    return queue == NULL || queue->count == 0;
}

size_t lm_queue_next_index(const lm_queue *queue, size_t current)
{
    if (lm_queue_is_empty(queue)) {
        return 0;
    }
    if (current + 1 >= queue->count) {
        return 0;
    }
    return current + 1;
}

size_t lm_queue_prev_index(const lm_queue *queue, size_t current)
{
    if (lm_queue_is_empty(queue)) {
        return 0;
    }
    if (current == 0 || current >= queue->count) {
        return queue->count - 1;
    }
    return current - 1;
}
