-- LOVE + RmlUI Integration
-- Loads the LOVE-Example-Browser for testing Love2D functionality
-- and renders RmlUi UI on top

-- Require rmlui module (registered from C++ via package.preload)
local rmlui = require("rmlui")

-- Add example-browser to Love2D's require search path so that
-- require("list"), require("lexer"), require("animation"), etc.
-- find the files in example-browser/
local currentPath = love.filesystem.getRequirePath()
love.filesystem.setRequirePath(currentPath .. ";example-browser/?.lua;example-browser/?/init.lua")

-- Load the Example Browser module (defines exf global and sets up love callbacks)
require("example-browser.main")

-- RmlUi initialization happens in C++ after love.boot completes
-- (after the first yield), so rmlui.createDocument() won't work here.
-- Documents are loaded from C++ after RmlUi::Init().
-- 
-- The love.draw and love.update callbacks are wrapped from C++
-- to call rmlui.render() and rmlui.update() automatically.
