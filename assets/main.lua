-- LOVE + RmlUI Integration
-- Loads the LOVE-Example-Browser for testing Love2D functionality

-- Add example-browser to Love2D's require search path so that
-- require("list"), require("lexer"), require("animation"), etc.
-- find the files in example-browser/
local currentPath = love.filesystem.getRequirePath()
love.filesystem.setRequirePath(currentPath .. ";example-browser/?.lua;example-browser/?/init.lua")

-- Load the Example Browser module (defines exf global and sets up love callbacks)
require("example-browser.main")
