/*
 * media_keys.m - macOS media keys without the fn key.
 *
 * MediaPlayer sends play/pause, next and previous to the app that owns the
 * Now Playing entry. That makes F8 (play/pause), F9 (next) and F7 (previous)
 * work while Lite Music is running, even when another app has focus.
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <MediaPlayer/MediaPlayer.h>

#include "media_keys.h"

static volatile int g_action = LM_MEDIA_NONE;
static volatile int g_playing = 0; /* 1 = playing, 2 = paused */

static void push_action(int action)
{
    __atomic_store_n(&g_action, action, __ATOMIC_RELEASE);
}

void lm_media_init(void)
{
    @autoreleasepool {
        MPRemoteCommandCenter *cc = [MPRemoteCommandCenter sharedCommandCenter];

        [cc.togglePlayPauseCommand
            addTargetWithHandler:^MPRemoteCommandHandlerStatus(
                MPRemoteCommandEvent *event) {
              (void)event;
              push_action(LM_MEDIA_TOGGLE);
              return MPRemoteCommandHandlerStatusSuccess;
            }];
        [cc.playCommand
            addTargetWithHandler:^MPRemoteCommandHandlerStatus(
                MPRemoteCommandEvent *event) {
              (void)event;
              if (__atomic_load_n(&g_playing, __ATOMIC_ACQUIRE) != 1) {
                  push_action(LM_MEDIA_TOGGLE);
              }
              return MPRemoteCommandHandlerStatusSuccess;
            }];
        [cc.pauseCommand
            addTargetWithHandler:^MPRemoteCommandHandlerStatus(
                MPRemoteCommandEvent *event) {
              (void)event;
              if (__atomic_load_n(&g_playing, __ATOMIC_ACQUIRE) == 1) {
                  push_action(LM_MEDIA_TOGGLE);
              }
              return MPRemoteCommandHandlerStatusSuccess;
            }];
        [cc.nextTrackCommand
            addTargetWithHandler:^MPRemoteCommandHandlerStatus(
                MPRemoteCommandEvent *event) {
              (void)event;
              push_action(LM_MEDIA_NEXT);
              return MPRemoteCommandHandlerStatusSuccess;
            }];
        [cc.previousTrackCommand
            addTargetWithHandler:^MPRemoteCommandHandlerStatus(
                MPRemoteCommandEvent *event) {
              (void)event;
              push_action(LM_MEDIA_PREV);
              return MPRemoteCommandHandlerStatusSuccess;
            }];

        cc.playCommand.enabled = YES;
        cc.pauseCommand.enabled = YES;
        cc.togglePlayPauseCommand.enabled = YES;
        cc.nextTrackCommand.enabled = YES;
        cc.previousTrackCommand.enabled = YES;
    }
}

void lm_media_update(const char *title, const char *artist, double elapsed,
                     double duration, int playing)
{
    @autoreleasepool {
        MPNowPlayingInfoCenter *center = [MPNowPlayingInfoCenter defaultCenter];

        __atomic_store_n(&g_playing, playing ? 1 : 2, __ATOMIC_RELEASE);
        if (title == NULL || title[0] == '\0') {
            center.nowPlayingInfo = nil;
            return;
        }

        NSMutableDictionary *info = [NSMutableDictionary dictionary];
        info[MPMediaItemPropertyTitle] =
            [NSString stringWithUTF8String:title];
        if (artist != NULL && artist[0] != '\0') {
            info[MPMediaItemPropertyArtist] =
                [NSString stringWithUTF8String:artist];
        }
        if (duration > 0.0) {
            info[MPMediaItemPropertyPlaybackDuration] = @(duration);
        }
        if (elapsed < 0.0) {
            elapsed = 0.0;
        }
        info[MPNowPlayingInfoPropertyElapsedPlaybackTime] = @(elapsed);
        info[MPNowPlayingInfoPropertyPlaybackRate] = @(playing ? 1.0 : 0.0);
        center.nowPlayingInfo = info;
        center.playbackState = playing ? MPNowPlayingPlaybackStatePlaying
                                       : MPNowPlayingPlaybackStatePaused;
    }
}

int lm_media_poll(void)
{
    int action;

    /* GLFW fetches events by hand and does not always drain the main queue.
     * Run the main run loop once for zero time so MediaPlayer handlers run. */
    @autoreleasepool {
        [[NSRunLoop mainRunLoop] runMode:NSDefaultRunLoopMode
                              beforeDate:[NSDate distantPast]];
    }
    action = __atomic_exchange_n(&g_action, LM_MEDIA_NONE, __ATOMIC_ACQ_REL);
    return action;
}

void lm_media_shutdown(void)
{
    @autoreleasepool {
        MPRemoteCommandCenter *cc = [MPRemoteCommandCenter sharedCommandCenter];
        MPNowPlayingInfoCenter *center = [MPNowPlayingInfoCenter defaultCenter];

        [cc.playCommand removeTarget:nil];
        [cc.pauseCommand removeTarget:nil];
        [cc.togglePlayPauseCommand removeTarget:nil];
        [cc.nextTrackCommand removeTarget:nil];
        [cc.previousTrackCommand removeTarget:nil];
        center.nowPlayingInfo = nil;
    }
}
