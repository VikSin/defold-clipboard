#include <dmsdk/sdk.h>
#include "clipboard_private.h"

#if defined(DM_PLATFORM_IOS)

#include <UIKit/UIKit.h>

void clipboard_to_clipboard(const char* text) {
	UIPasteboard *pasteboard = [UIPasteboard generalPasteboard];
	[pasteboard setPersistent:TRUE];
	[pasteboard setString:[NSString stringWithUTF8String:text]];
}

const char* clipboard_from_clipboard() {
	UIPasteboard *pasteboard = [UIPasteboard generalPasteboard];
	return [[pasteboard string] UTF8String];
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
	dmLogWarning("clipboard: image clipboard is not implemented on iOS yet");
}

#endif
