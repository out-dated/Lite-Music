/*
 * track.h - one playable track.
 *
 * Ownership: every char* field in lm_track is heap allocated and owned by
 * the struct itself. lm_track_free() releases all of them and resets the
 * struct to zero. lm_track_copy() performs a deep copy (no shared pointers).
 * A track is "valid" when video_id is a non-empty string.
 */
#ifndef LITEMUSIC_TRACK_H
#define LITEMUSIC_TRACK_H

#include <stdint.h>

typedef struct lm_track {
    char *video_id;       /* InnerTube videoId, required */
    char *title;          /* display title, may be NULL */
    char *artists;       /* comma separated artists, may be NULL */
    char *album;          /* album name, may be NULL */
    char *thumbnail_url;  /* best thumbnail URL, may be NULL */
    int64_t duration_ms;  /* 0 when unknown */
} lm_track;

void lm_track_init(lm_track *track);
void lm_track_free(lm_track *track);           /* safe on zeroed struct */
int lm_track_copy(lm_track *dst, const lm_track *src); /* 0 ok, -1 no mem */
int lm_track_is_valid(const lm_track *track);

/* Replace one field (deep copy of value). Returns 0 on success. */
int lm_track_set_video_id(lm_track *track, const char *value);
int lm_track_set_title(lm_track *track, const char *value);
int lm_track_set_artists(lm_track *track, const char *value);
int lm_track_set_album(lm_track *track, const char *value);
int lm_track_set_thumbnail_url(lm_track *track, const char *value);

#endif /* LITEMUSIC_TRACK_H */
