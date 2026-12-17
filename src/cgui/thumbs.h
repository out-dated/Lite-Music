/*
 * thumbs.h - cover art: curl worker, disk cache, GL textures.
 */
#ifndef LM_THUMBS_H
#define LM_THUMBS_H

#include "lm.h"

#include <pthread.h>

#define THUMB_MAX 420
#define THUMB_SIZE 256
#define THUMB_WORKERS 3

typedef struct Thumb {
    char id[LM_VIDEO_ID];
    unsigned int tex;
    bool loading;
    bool failed;
    int used;
} Thumb;

typedef struct Thumbs {
    Thumb items[THUMB_MAX];
    int count;
    pthread_t threads[THUMB_WORKERS];
    int thread_count;
    pthread_mutex_t lock;
    pthread_cond_t wake;
    bool running;
    void *jobs;
    void *done;
    int job_count;
    int job_head, job_tail;
    int done_count;
    int done_head, done_tail;
} Thumbs;

void thumbs_init(Thumbs *t);
void thumbs_free(Thumbs *t);
void thumbs_poll(Thumbs *t);
unsigned int thumb_for(Thumbs *t, const Track *track);
unsigned int thumb_texture(Thumbs *t, const char *video_id);
void thumbs_clear(Thumbs *t);
float thumb_placeholder_tone(const char *video_id);

#endif
