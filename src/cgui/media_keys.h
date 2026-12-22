/*
 * media_keys.h - macOS media keys (F7/F8/F9) and Now Playing info.
 *
 * The keys are delivered as remote commands from MediaPlayer. The handlers
 * only record a pending action; the frame loop polls it on the main thread.
 */
#ifndef LM_MEDIA_KEYS_H
#define LM_MEDIA_KEYS_H

enum {
    LM_MEDIA_NONE = 0,
    LM_MEDIA_TOGGLE,
    LM_MEDIA_NEXT,
    LM_MEDIA_PREV
};

/* Register the remote command handlers. Call once after the window exists. */
void lm_media_init(void);

/* Publish the current song for Control Center and the media keys.
 * title == NULL or "" clears the Now Playing entry. */
void lm_media_update(const char *title, const char *artist, double elapsed,
                     double duration, int playing);

/* Return the pending action (LM_MEDIA_*) and clear it. */
int lm_media_poll(void);

/* Queue an action. Windows uses this for the F7/F8/F9 keys. */
void lm_media_push(int action);

void lm_media_shutdown(void);

#endif
