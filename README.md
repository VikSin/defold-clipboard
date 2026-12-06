![](logo.png)

# Defold Clipboard
[Defold](https://www.defold.com) native extension to access the clipboard.

## System requirements
The extension currently supports OSX, Windows, Linux (contributed by AsakuraMizu), iOS and Android.

## Limitations
The extension will not support HTML5 as clipboard access is restricted in browsers due to security reasons.

## Installation
You can use the Clipboard extension in your own project by adding this project as a [Defold library dependency](http://www.defold.com/manuals/libraries/). Open your game.project file and in the dependencies field under project add:

https://github.com/britzl/defold-clipboard/archive/master.zip

Or point to the ZIP file of a [specific release](https://github.com/britzl/defold-clipboard/releases).

## Usage

### clipboard.copy(text)
Copy text to the clipboard.

**PARAMETERS**
* ```text``` (string)

### clipboard.paste()
Get text from the clipboard.

**RETURNS**
* ```text``` (string)

### clipboard.has_image()
Check if the clipboard contains an image.

**RETURNS**
* ```has_image``` (boolean)

### clipboard.paste_image()
Get an image from the clipboard. The image is returned as premultiplied RGBA8
pixels, tightly packed and ordered top-down, which is the format expected by
Defold textures.

**RETURNS**
* ```image``` (table|nil) table with `width`, `height` and `data` fields, or `nil` if the clipboard does not contain an image

### clipboard.copy_image(data, width, height)
Copy an image to the clipboard. `data` must be premultiplied RGBA8, tightly
packed and top-down. A typical way to get this data is from `clipboard.paste_image()`.

**PARAMETERS**
* ```data``` (string)
* ```width``` (number)
* ```height``` (number)

## Image example

```lua
local image = clipboard.paste_image()
if image then
    gui.delete_texture("clipboard_image")
    if gui.new_texture("clipboard_image", image.width, image.height, "rgba", image.data, true) then
        gui.set_texture(gui.get_node("image"), "clipboard_image")
    end
end
```

> **Note:** The buffer uses premultiplied alpha, matching Defold's texture format.
> Image copy/paste is currently implemented on Linux (X11, including XWayland) and
> Android. macOS, iOS and Windows currently support text only. Native Wayland is not
> yet supported.
