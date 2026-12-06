#include "clipboard_private.h"
#include <dmsdk/sdk.h>

#if defined(DM_PLATFORM_LINUX)

// Inspired by https://github.com/exebook/x11clipboard

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <dmsdk/dlib/thread.h>

#include <atomic>
#include <cstring>
#include <mutex>
#include <string>
#include <unistd.h>
#include <vector>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#include "stb_image.h"

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

static Display* g_display = 0;
static Window g_window = 0;
static dmThread::Thread g_loop_thread = 0;
static std::atomic<bool> g_exit(false);
static std::mutex g_mutex;

static Atom g_atom_clipboard = 0;
static Atom g_atom_targets = 0;
static Atom g_atom_utf8 = 0;
static Atom g_atom_text = 0;
static Atom g_atom_png = 0;
static Atom g_atom_bmp = 0;
static Atom g_atom_jpeg = 0;
static Atom g_atom_incr = 0;

static std::string g_text;
static std::vector<unsigned char> g_png;
static std::vector<unsigned char> g_bmp;
static bool g_has_text = false;
static bool g_has_image = false;

// Separate connection and window used for requesting clipboard data. This keeps
// read requests from racing with the event loop that serves our own selection.
static Display* g_paste_display = 0;
static Window g_paste_window = 0;
static Atom g_paste_property = 0;

static void WriteToVector(void* context, void* data, int size) {
    std::vector<unsigned char>* out = (std::vector<unsigned char>*)context;
    const unsigned char* bytes = (const unsigned char*)data;
    out->insert(out->end(), bytes, bytes + size);
}

static void AppendProperty(std::vector<unsigned char>& out, const unsigned char* data, int format, unsigned long items) {
    if (!data || items == 0) {
        return;
    }
    size_t size = 0;
    if (format == 8) {
        size = (size_t)items;
    } else if (format == 16) {
        size = (size_t)items * 2;
    } else if (format == 32) {
        // Xlib returns format 32 properties as an array of longs.
        size = (size_t)items * sizeof(long);
    }
    const unsigned char* bytes = (const unsigned char*)data;
    out.insert(out.end(), bytes, bytes + size);
}

static bool WaitForTypedEvent(Display* display, Window window, int type, XEvent* out, int timeout_ms) {
    for (int i = 0; i < timeout_ms; ++i) {
        if (XCheckTypedWindowEvent(display, window, type, out)) {
            return true;
        }
        usleep(1000);
    }
    return false;
}

static void DrainPropertyNotifies(Display* display, Window window) {
    XEvent event;
    while (XCheckTypedWindowEvent(display, window, PropertyNotify, &event)) {
    }
}

static bool WaitForPropertyNotify(Display* display, Window window, Atom property, XEvent* out, int timeout_ms) {
    for (int i = 0; i < timeout_ms; ++i) {
        XEvent event;
        while (XCheckTypedWindowEvent(display, window, PropertyNotify, &event)) {
            if (event.xproperty.atom == property && event.xproperty.state == PropertyNewValue) {
                *out = event;
                return true;
            }
        }
        usleep(1000);
    }
    return false;
}

static bool EnsurePasteDisplay() {
    if (g_paste_display) {
        return true;
    }
    g_paste_display = XOpenDisplay(0);
    if (!g_paste_display) {
        return false;
    }
    const int screen = DefaultScreen(g_paste_display);
    g_paste_window = XCreateSimpleWindow(g_paste_display, RootWindow(g_paste_display, screen),
                                         0, 0, 1, 1, 0, 0, 0);
    g_paste_property = XInternAtom(g_paste_display, "DEFOLD_CLIPBOARD_SELECTION", False);
    XSelectInput(g_paste_display, g_paste_window, PropertyChangeMask);
    XFlush(g_paste_display);
    return true;
}

static bool ReadIncr(Display* display, Window window, Atom property,
                     std::vector<unsigned char>& out, int* out_format, unsigned long* out_items) {
    *out_format = 0;
    *out_items = 0;
    for (;;) {
        XEvent event;
        if (!WaitForPropertyNotify(display, window, property, &event, 5000)) {
            return false;
        }

        Atom type = None;
        int format = 0;
        unsigned long items = 0;
        unsigned long bytes_after = 0;
        unsigned char* data = 0;
        const int rc = XGetWindowProperty(display, window, property, 0, 0x1fffffff, True,
                                          AnyPropertyType, &type, &format, &items,
                                          &bytes_after, &data);
        if (rc != Success) {
            if (data) {
                XFree(data);
            }
            return false;
        }

        if (items == 0) {
            if (data) {
                XFree(data);
            }
            return true;
        }

        if (*out_format == 0) {
            *out_format = format;
        }
        AppendProperty(out, data, format, items);
        *out_items += items;
        if (data) {
            XFree(data);
        }
    }
}

static bool QuerySelection(Atom target, std::vector<unsigned char>& out,
                           int* out_format, unsigned long* out_items) {
    out.clear();
    *out_format = 0;
    *out_items = 0;

    if (!EnsurePasteDisplay()) {
        return false;
    }

    Display* display = g_paste_display;
    Window window = g_paste_window;
    Atom property = g_paste_property;

    XDeleteProperty(display, window, property);
    XConvertSelection(display, g_atom_clipboard, target, property, window, CurrentTime);
    XFlush(display);

    XEvent event;
    if (!WaitForTypedEvent(display, window, SelectionNotify, &event, 2000)) {
        return false;
    }
    if (event.xselection.selection != g_atom_clipboard || event.xselection.property == None) {
        return false;
    }

    Atom type = None;
    int format = 0;
    unsigned long items = 0;
    unsigned long bytes_after = 0;
    unsigned char* data = 0;
    int rc = XGetWindowProperty(display, window, property, 0, 0, False, AnyPropertyType,
                                &type, &format, &items, &bytes_after, &data);
    if (data) {
        XFree(data);
        data = 0;
    }
    if (rc != Success) {
        return false;
    }

    if (type == g_atom_incr) {
        // Drop the PropertyNotify generated when the owner set up the INCR
        // property; otherwise it is mistaken for the first data chunk.
        DrainPropertyNotifies(display, window);
        // Deleting the INCR property signals the owner to start sending chunks.
        XDeleteProperty(display, window, property);
        XFlush(display);
        return ReadIncr(display, window, property, out, out_format, out_items);
    }

    const unsigned long length = bytes_after / 4 + 1;
    rc = XGetWindowProperty(display, window, property, 0, length, True, AnyPropertyType,
                            &type, &format, &items, &bytes_after, &data);
    if (rc != Success) {
        if (data) {
            XFree(data);
        }
        return false;
    }

    AppendProperty(out, data, format, items);
    *out_format = format;
    *out_items = items;
    if (data) {
        XFree(data);
    }
    return true;
}

static void SendSelectionNotify(XSelectionRequestEvent* request, Atom property) {
    XSelectionEvent event = {0};
    event.type = SelectionNotify;
    event.display = request->display;
    event.requestor = request->requestor;
    event.selection = request->selection;
    event.target = request->target;
    event.time = request->time;
    event.property = property;
    XSendEvent(request->display, request->requestor, False, NoEventMask, (XEvent*)&event);
}

static void HandleSelectionRequest(XSelectionRequestEvent* request) {
    Atom property = request->property;
    if (property == None) {
        property = request->target;
    }

    if (request->selection != g_atom_clipboard) {
        SendSelectionNotify(request, None);
        return;
    }

    bool sent = false;
    if (request->target == g_atom_targets) {
        Atom targets[8];
        int count = 0;
        targets[count++] = g_atom_targets;
        if (g_has_text) {
            targets[count++] = g_atom_utf8;
            targets[count++] = XA_STRING;
            targets[count++] = g_atom_text;
        }
        if (g_has_image) {
            targets[count++] = g_atom_png;
            targets[count++] = g_atom_bmp;
        }
        XChangeProperty(g_display, request->requestor, property, XA_ATOM, 32,
                        PropModeReplace, (unsigned char*)targets, count);
        sent = true;
    } else if (g_has_text &&
               (request->target == g_atom_utf8 || request->target == XA_STRING || request->target == g_atom_text)) {
        Atom type = (request->target == g_atom_utf8) ? g_atom_utf8 : XA_STRING;
        XChangeProperty(g_display, request->requestor, property, type, 8, PropModeReplace,
                        (const unsigned char*)g_text.data(), (int)g_text.size());
        sent = true;
    } else if (g_has_image && request->target == g_atom_png && !g_png.empty()) {
        XChangeProperty(g_display, request->requestor, property, g_atom_png, 8, PropModeReplace,
                        g_png.data(), (int)g_png.size());
        sent = true;
    } else if (g_has_image && request->target == g_atom_bmp && !g_bmp.empty()) {
        XChangeProperty(g_display, request->requestor, property, g_atom_bmp, 8, PropModeReplace,
                        g_bmp.data(), (int)g_bmp.size());
        sent = true;
    }

    SendSelectionNotify(request, sent ? property : None);
}

void EventLoop(void* user_data) {
    while (!g_exit.load()) {
        bool handled = false;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            XEvent event;
            while (XCheckTypedWindowEvent(g_display, g_window, SelectionRequest, &event)) {
                HandleSelectionRequest(&event.xselectionrequest);
                handled = true;
            }
            while (XCheckTypedWindowEvent(g_display, g_window, SelectionClear, &event)) {
                if (event.xselectionclear.selection == g_atom_clipboard) {
                    g_text.clear();
                    g_png.clear();
                    g_bmp.clear();
                    g_has_text = false;
                    g_has_image = false;
                }
                handled = true;
            }
            if (handled) {
                XFlush(g_display);
            }
        }
        if (!handled) {
            usleep(5000);
        }
    }
}

void InitializeLinuxClipboard() {
    g_display = XOpenDisplay(0);
    if (!g_display) {
        dmLogError("clipboard: unable to open X11 display");
        return;
    }

    const int screen = DefaultScreen(g_display);
    g_window = XCreateSimpleWindow(g_display, RootWindow(g_display, screen), 0, 0, 1, 1, 0,
                                   BlackPixel(g_display, screen), WhitePixel(g_display, screen));

    g_atom_clipboard = XInternAtom(g_display, "CLIPBOARD", False);
    g_atom_targets = XInternAtom(g_display, "TARGETS", False);
    g_atom_utf8 = XInternAtom(g_display, "UTF8_STRING", False);
    g_atom_text = XInternAtom(g_display, "TEXT", False);
    g_atom_png = XInternAtom(g_display, "image/png", False);
    g_atom_bmp = XInternAtom(g_display, "image/bmp", False);
    g_atom_jpeg = XInternAtom(g_display, "image/jpeg", False);
    g_atom_incr = XInternAtom(g_display, "INCR", False);
    XFlush(g_display);

    g_exit = false;
    g_loop_thread = dmThread::New(EventLoop, 0x100000, 0, "defclip");
}

void FinalizeLinuxClipboard() {
    g_exit = true;
    if (g_loop_thread) {
        dmThread::Join(g_loop_thread);
        g_loop_thread = 0;
    }

    if (g_paste_display) {
        XDestroyWindow(g_paste_display, g_paste_window);
        XCloseDisplay(g_paste_display);
        g_paste_display = 0;
        g_paste_window = 0;
    }

    if (g_display) {
        XDestroyWindow(g_display, g_window);
        XCloseDisplay(g_display);
        g_display = 0;
        g_window = 0;
    }
}

void clipboard_to_clipboard(const char* text) {
    if (!g_display || !g_window) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_text = text ? text : "";
        g_png.clear();
        g_bmp.clear();
        g_has_text = true;
        g_has_image = false;
        XSetSelectionOwner(g_display, g_atom_clipboard, g_window, CurrentTime);
        XFlush(g_display);
        if (XGetSelectionOwner(g_display, g_atom_clipboard) != g_window) {
            dmLogWarning("clipboard: unable to become selection owner");
        }
    }
}

const char* clipboard_from_clipboard() {
    if (!g_display) {
        return "";
    }

    static std::string cached;
    Atom targets[] = { g_atom_utf8, XA_STRING, g_atom_text };
    for (size_t i = 0; i < sizeof(targets) / sizeof(targets[0]); ++i) {
        std::vector<unsigned char> data;
        int format = 0;
        unsigned long items = 0;
        if (!QuerySelection(targets[i], data, &format, &items)) {
            continue;
        }
        if (format == 8 && !data.empty()) {
            cached.assign((const char*)data.data(), data.size());
            return cached.c_str();
        }
    }
    return "";
}

bool clipboard_has_image() {
    if (!g_display) {
        return false;
    }

    std::vector<unsigned char> data;
    int format = 0;
    unsigned long items = 0;
    if (!QuerySelection(g_atom_targets, data, &format, &items) || format != 32) {
        return false;
    }

    const Atom* targets = (const Atom*)data.data();
    for (unsigned long i = 0; i < items; ++i) {
        if (targets[i] == g_atom_png || targets[i] == g_atom_bmp || targets[i] == g_atom_jpeg) {
            return true;
        }
    }
    return false;
}

bool clipboard_from_clipboard_image(unsigned char** out_rgba, int* out_width, int* out_height) {
    if (!out_rgba || !out_width || !out_height) {
        return false;
    }
    *out_rgba = 0;
    *out_width = 0;
    *out_height = 0;

    if (!g_display) {
        return false;
    }

    Atom targets[] = { g_atom_png, g_atom_bmp, g_atom_jpeg };
    for (size_t i = 0; i < sizeof(targets) / sizeof(targets[0]); ++i) {
        std::vector<unsigned char> data;
        int format = 0;
        unsigned long items = 0;
        if (!QuerySelection(targets[i], data, &format, &items) || data.empty()) {
            continue;
        }

        int width = 0;
        int height = 0;
        int components = 0;
        unsigned char* pixels = stbi_load_from_memory(data.data(), (int)data.size(),
                                                      &width, &height, &components, 4);
        if (!pixels) {
            continue;
        }

        clipboard_premultiply_rgba(pixels, width, height);
        *out_rgba = pixels;
        *out_width = width;
        *out_height = height;
        return true;
    }

    return false;
}

void clipboard_to_clipboard_image(const unsigned char* rgba, int width, int height) {
    if (!g_display || !g_window || !rgba || width <= 0 || height <= 0) {
        return;
    }

    std::vector<unsigned char> pixels((size_t)width * (size_t)height * 4);
    memcpy(pixels.data(), rgba, pixels.size());
    clipboard_unpremultiply_rgba(pixels.data(), width, height);

    std::vector<unsigned char> png;
    std::vector<unsigned char> bmp;
    if (!stbi_write_png_to_func(WriteToVector, &png, width, height, 4,
                                pixels.data(), width * 4)) {
        dmLogError("clipboard: failed to encode clipboard image to PNG");
        return;
    }
    stbi_write_bmp_to_func(WriteToVector, &bmp, width, height, 4, pixels.data());

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_text.clear();
        g_png.swap(png);
        g_bmp.swap(bmp);
        g_has_text = false;
        g_has_image = true;
        XSetSelectionOwner(g_display, g_atom_clipboard, g_window, CurrentTime);
        XFlush(g_display);
        if (XGetSelectionOwner(g_display, g_atom_clipboard) != g_window) {
            dmLogWarning("clipboard: unable to become selection owner");
        }
    }
}

#endif
