/*
 * file_dialog.m - native open panel for the background picker.
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>

#include "file_dialog.h"

bool lm_pick_image(char *out, size_t size)
{
    bool picked = false;

    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        NSOpenPanel *panel = [NSOpenPanel openPanel];

        [app activateIgnoringOtherApps:YES];
        panel.title = @"Choose a background image";
        panel.message = @"Pick a photo to show behind the app.";
        panel.prompt = @"Use image";
        panel.allowsMultipleSelection = NO;
        panel.canChooseDirectories = NO;
        panel.canChooseFiles = YES;
        panel.resolvesAliases = YES;

        if ([panel runModal] == NSModalResponseOK) {
            NSURL *url = panel.URL;
            const char *path = url != nil ? url.path.UTF8String : NULL;
            if (path != NULL && path[0] != '\0') {
                snprintf(out, size, "%s", path);
                picked = true;
            }
        }
    }
    return picked;
}
