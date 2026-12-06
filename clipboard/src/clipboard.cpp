/**
 * Defold native extension to access the clipboard
 * @document
 * @namespace clipboard
 */

#define EXTENSION_NAME clipboard
#define LIB_NAME "clipboard"
#define MODULE_NAME "clipboard"

#include <dmsdk/sdk.h>

#if defined(DM_PLATFORM_OSX) || defined(DM_PLATFORM_WINDOWS) || defined(DM_PLATFORM_LINUX) || defined(DM_PLATFORM_ANDROID) || defined(DM_PLATFORM_IOS)

#include "clipboard_private.h"
#include <stdint.h>

void clipboard_free(void* ptr) {
    free(ptr);
}

/**
 * Copy text to the clipboard.
 * @name copy
 * @string text
 */
static int copy_to_clipboard(lua_State* L) {
    const char* str = luaL_checkstring(L, 1);
    clipboard_to_clipboard(str);
    return 0;
}

/**
 * Get text from the clipboard.
 * @name paste
 * @treturn string text
 */
static int paste_from_clipboard(lua_State* L) {
    const char* text = clipboard_from_clipboard();
    lua_pushstring(L, text);
    return 1;
}

/**
 * Check if the clipboard contains an image.
 * @name has_image
 * @treturn boolean true if the clipboard contains an image
 */
static int has_image(lua_State* L) {
    lua_pushboolean(L, clipboard_has_image());
    return 1;
}

/**
 * Get an image from the clipboard.
 * The returned data is premultiplied RGBA8, tightly packed, top-down.
 * @name paste_image
 * @treturn table|nil image table with width, height and data, or nil if no image
 */
static int paste_image_from_clipboard(lua_State* L) {
    unsigned char* rgba = 0;
    int width = 0;
    int height = 0;
    const bool ok = clipboard_from_clipboard_image(&rgba, &width, &height);
    if (!ok || !rgba || width <= 0 || height <= 0) {
        if (rgba) {
            clipboard_free(rgba);
        }
        lua_pushnil(L);
        return 1;
    }

    lua_newtable(L);
    lua_pushlstring(L, (const char*)rgba, (size_t)width * (size_t)height * 4);
    lua_setfield(L, -2, "data");
    lua_pushinteger(L, width);
    lua_setfield(L, -2, "width");
    lua_pushinteger(L, height);
    lua_setfield(L, -2, "height");

    clipboard_free(rgba);
    return 1;
}

/**
 * Copy an image to the clipboard.
 * The data must be premultiplied RGBA8, tightly packed, top-down.
 * @name copy_image
 * @param data string premultiplied RGBA8 pixel data
 * @param width number image width
 * @param height number image height
 */
static int copy_image_to_clipboard(lua_State* L) {
    size_t length = 0;
    const char* data = luaL_checklstring(L, 1, &length);
    const lua_Integer width = luaL_checkinteger(L, 2);
    const lua_Integer height = luaL_checkinteger(L, 3);

    if (width <= 0 || height <= 0) {
        return luaL_error(L, "clipboard.copy_image: width and height must be positive");
    }
    if ((size_t)width > SIZE_MAX / (size_t)height / 4) {
        return luaL_error(L, "clipboard.copy_image: image is too large");
    }

    const size_t expected = (size_t)width * (size_t)height * 4;
    if (length < expected) {
        return luaL_error(L, "clipboard.copy_image: expected at least %d bytes of RGBA data, got %d",
                          (int)expected, (int)length);
    }

    clipboard_to_clipboard_image((const unsigned char*)data, (int)width, (int)height);
    return 0;
}

static const luaL_reg Module_methods[] =
{
    {"copy", copy_to_clipboard},
    {"paste", paste_from_clipboard},
    {"has_image", has_image},
    {"paste_image", paste_image_from_clipboard},
    {"copy_image", copy_image_to_clipboard},
    {0, 0}
};

static void LuaInit(lua_State* L)
{
    int top = lua_gettop(L);
    luaL_register(L, MODULE_NAME, Module_methods);
    lua_pop(L, 1);
    assert(top == lua_gettop(L));
}

dmExtension::Result AppInitializeClipboard(dmExtension::AppParams* params)
{
    return dmExtension::RESULT_OK;
}

dmExtension::Result InitializeClipboard(dmExtension::Params* params)
{
    LuaInit(params->m_L);
    #if defined(DM_PLATFORM_LINUX)
    InitializeLinuxClipboard();
    #endif
    return dmExtension::RESULT_OK;
}

dmExtension::Result AppFinalizeClipboard(dmExtension::AppParams* params)
{
    #if defined(DM_PLATFORM_LINUX)
    FinalizeLinuxClipboard();
    #endif
    return dmExtension::RESULT_OK;
}

dmExtension::Result FinalizeClipboard(dmExtension::Params* params)
{
    return dmExtension::RESULT_OK;
}

#else

static dmExtension::Result AppInitializeClipboard(dmExtension::AppParams* params)
{
    dmLogWarning("Registered %s (null) Extension\n", MODULE_NAME);
    return dmExtension::RESULT_OK;
}

static dmExtension::Result InitializeClipboard(dmExtension::Params* params)
{
    return dmExtension::RESULT_OK;
}

static dmExtension::Result AppFinalizeClipboard(dmExtension::AppParams* params)
{
    return dmExtension::RESULT_OK;
}

static dmExtension::Result FinalizeClipboard(dmExtension::Params* params)
{
    return dmExtension::RESULT_OK;
}

#endif

DM_DECLARE_EXTENSION(EXTENSION_NAME, LIB_NAME, AppInitializeClipboard, AppFinalizeClipboard, InitializeClipboard, 0, 0, FinalizeClipboard)
