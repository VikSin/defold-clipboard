#pragma once

#include <dmsdk/sdk.h>
#include <stdlib.h>

extern void clipboard_to_clipboard(const char* text);
extern const char* clipboard_from_clipboard();

// Image support. Images are exchanged as tightly packed RGBA8 pixels,
// row-major and top-down. The buffer used by Defold is premultiplied alpha.
extern bool clipboard_has_image();
extern bool clipboard_from_clipboard_image(unsigned char** rgba, int* width, int* height);
extern void clipboard_to_clipboard_image(const unsigned char* rgba, int width, int height);
extern void clipboard_free(void* ptr);

static inline void clipboard_premultiply_rgba(unsigned char* rgba, int width, int height)
{
    const int count = width * height;
    for (int i = 0; i < count; ++i) {
        unsigned char* p = rgba + i * 4;
        const unsigned int a = p[3];
        if (a == 255) {
            continue;
        }
        p[0] = (unsigned char)((p[0] * a + 127) / 255);
        p[1] = (unsigned char)((p[1] * a + 127) / 255);
        p[2] = (unsigned char)((p[2] * a + 127) / 255);
    }
}

static inline void clipboard_unpremultiply_rgba(unsigned char* rgba, int width, int height)
{
    const int count = width * height;
    for (int i = 0; i < count; ++i) {
        unsigned char* p = rgba + i * 4;
        const unsigned int a = p[3];
        if (a == 0) {
            p[0] = 0;
            p[1] = 0;
            p[2] = 0;
            continue;
        }
        if (a == 255) {
            continue;
        }
        unsigned int r = (p[0] * 255 + a / 2) / a;
        unsigned int g = (p[1] * 255 + a / 2) / a;
        unsigned int b = (p[2] * 255 + a / 2) / a;
        p[0] = (unsigned char)(r > 255 ? 255 : r);
        p[1] = (unsigned char)(g > 255 ? 255 : g);
        p[2] = (unsigned char)(b > 255 ? 255 : b);
    }
}

#if defined(DM_PLATFORM_LINUX)
extern void InitializeLinuxClipboard();
extern void FinalizeLinuxClipboard();
#endif
