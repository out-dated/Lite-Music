/*
 * Compatibility shim for the universal libmpv framework build.
 *
 * That build keeps Swift references from mpv's macOS app shell (Application
 * and AppHub) as dynamic-lookup imports, even in the audio library. libmpv
 * calls +[AppHub shared] and the init methods from mp_create, so provide
 * harmless stand-ins with the same runtime class and selector names.
 */
#import <Foundation/Foundation.h>

typedef struct mpv_handle mpv_handle;
extern void mpv_destroy(mpv_handle *ctx);

__attribute__((objc_runtime_name("_TtC5swift6AppHub")))
@interface SwiftAppHubStub : NSObject
+ (instancetype)shared;
- (void)initMpv:(void *)mpv;
- (void)initInput:(void *)input;
- (void)initCocoaCb;
- (void)startRemote;
- (void)stopRemote;
@end
@implementation SwiftAppHubStub
+ (instancetype)shared
{
    static SwiftAppHubStub *hub;
    if (hub == nil) {
        hub = [[self alloc] init];
    }
    return hub;
}
/* mpv's macOS layer gives AppHub an extra client handle. Real AppHub
 * destroys it right away when the process is not mpv's own Cocoa app (as in
 * libmpv clients). Leaving the handle open blocks playback on "Waiting for
 * scripts..." forever. */
- (void)initMpv:(void *)mpv
{
    if (mpv != NULL) {
        mpv_destroy((mpv_handle *)mpv);
    }
}
- (void)initInput:(void *)input { (void)input; }
- (void)initCocoaCb {}
- (void)startRemote {}
- (void)stopRemote {}
@end

__attribute__((objc_runtime_name("_TtC5swift11Application")))
@interface SwiftApplicationStub : NSObject
@end
@implementation SwiftApplicationStub
@end
