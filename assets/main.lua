-- LOVE + RmlUI Integration
-- Loads the LOVE-Example-Browser for testing Love2D and renders RmlUi UI on top.
-- RmlUi's Lua API is registered by C++ after boot (rmlui_context global, etc.).

-- Add example-browser to Love2D's require search path.
local currentPath = love.filesystem.getRequirePath()
love.filesystem.setRequirePath(currentPath .. ";example-browser/?.lua;example-browser/?/init.lua")

-- Load the Example Browser module (defines exf global and sets up love callbacks).
require("example-browser.main")

-- RmlUi is initialized in C++ after love.boot completes. Use rmlui_context (Lua
-- global) and related globals to interact with RmlUi from your scripts.
