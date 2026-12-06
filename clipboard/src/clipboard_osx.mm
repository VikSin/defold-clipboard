#include <dmsdk/sdk.h>
#include "clipboard_private.h"

#if defined(DM_PLATFORM_OSX)

#include <AppKit/AppKit.h>

void clipboard_to_clipboard(const char* text) {
    NSPasteboard *pasteboard = [NSPasteboard generalPasteboard];
    [pasteboard clearContents];
    NSMutableArray *array = [[NSMutableArray alloc] init];
    [array addObject:[NSString stringWithUTF8String:text]];
    [pasteboard writeObjects:array];
}

const char* clipboard_from_clipboard() {
    NSPasteboard *pasteboard = [NSPasteboard generalPasteboard];
    NSArray *classArray = [NSArray arrayWithObject:[NSString class]];
    NSDictionary *options = [NSDictionary dictionary];
    BOOL ok = [pasteboard canReadObjectForClasses:classArray options:options];
    if (ok) {
        NSArray *objectsToPaste = [pasteboard readObjectsForClasses:classArray options:options];
        NSString *text = [objectsToPaste objectAtIndex:0];
        return [text UTF8String];
    }
    return "";
}

bool clipboard_has_image() {
    return false;
}

bool clipboard_from_clipboard_image(unsigned char** rgba, int* width, int* height) {
    if (rgba) *rgba = 0;
    if (width) *width = 0;
    if (height) *height = 0;
    return false;
}

void clipboard_to_clipboard_image(const unsigned char* rgba, int width, int height) {
    (void)rgba;
    (void)width;
    (void)height;
    dmLogWarning("clipboard: image clipboard is not implemented on macOS yet");
}

#endif
