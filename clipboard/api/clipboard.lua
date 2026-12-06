---@meta
---@diagnostic disable: lowercase-global
---@diagnostic disable: missing-return
--[[
Defold native extension to access the clipboard
This is a generated file. Do not modify. Created using https://github.com/britzl/generatedocs
--]]

---@class defold_api.clipboard
clipboard = {}
---@param text string
function clipboard.copy(text) end
---@return string text
function clipboard.paste() end

---Check if the clipboard contains an image.
---@return boolean has_image
function clipboard.has_image() end

---@class clipboard.image
---@field width number image width in pixels
---@field height number image height in pixels
---@field data string premultiplied RGBA8 pixel data, tightly packed and top-down

---Get an image from the clipboard.
---@return clipboard.image|nil image
function clipboard.paste_image() end

---Copy an image to the clipboard. The data must be premultiplied RGBA8,
---tightly packed and top-down.
---@param data string premultiplied RGBA8 pixel data
---@param width number image width in pixels
---@param height number image height in pixels
function clipboard.copy_image(data, width, height) end
