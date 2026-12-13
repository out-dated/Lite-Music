#include "litemusic/track.h"

#include <stdlib.h>
#include <string.h>

#include "litemusic/util.h"

void lm_track_init(lm_track *track)
{
    if (track == NULL) {
        return;
    }
    memset(track, 0, sizeof(*track));
}

void lm_track_free(lm_track *track)
{
    if (track == NULL) {
        return;
    }
    free(track->video_id);
    free(track->title);
    free(track->artists);
    free(track->album);
    free(track->thumbnail_url);
    memset(track, 0, sizeof(*track));
}

int lm_track_copy(lm_track *dst, const lm_track *src)
{
    lm_track tmp;

    if (dst == NULL || src == NULL) {
        return -1;
    }
    lm_track_init(&tmp);
    if ((src->video_id != NULL && lm_str_replace(&tmp.video_id, src->video_id) != 0) ||
        (src->title != NULL && lm_str_replace(&tmp.title, src->title) != 0) ||
        (src->artists != NULL && lm_str_replace(&tmp.artists, src->artists) != 0) ||
        (src->album != NULL && lm_str_replace(&tmp.album, src->album) != 0) ||
        (src->thumbnail_url != NULL &&
         lm_str_replace(&tmp.thumbnail_url, src->thumbnail_url) != 0)) {
        lm_track_free(&tmp);
        return -1;
    }
    tmp.duration_ms = src->duration_ms;
    lm_track_free(dst);
    *dst = tmp;
    return 0;
}

int lm_track_is_valid(const lm_track *track)
{
    return track != NULL && track->video_id != NULL && track->video_id[0] != '\0';
}

int lm_track_set_video_id(lm_track *track, const char *value)
{
    return (track != NULL && lm_str_replace(&track->video_id, value) == 0) ? 0 : -1;
}

int lm_track_set_title(lm_track *track, const char *value)
{
    return (track != NULL && lm_str_replace(&track->title, value) == 0) ? 0 : -1;
}

int lm_track_set_artists(lm_track *track, const char *value)
{
    return (track != NULL && lm_str_replace(&track->artists, value) == 0) ? 0 : -1;
}

int lm_track_set_album(lm_track *track, const char *value)
{
    return (track != NULL && lm_str_replace(&track->album, value) == 0) ? 0 : -1;
}

int lm_track_set_thumbnail_url(lm_track *track, const char *value)
{
    return (track != NULL && lm_str_replace(&track->thumbnail_url, value) == 0) ? 0 : -1;
}
