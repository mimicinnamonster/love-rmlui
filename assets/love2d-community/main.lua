local currentPath = love.filesystem.getRequirePath()
love.filesystem.setRequirePath(currentPath .. ";love2d-community/?.lua;love2d-community/?/init.lua;love2d-community/example-browser/?.lua;love2d-community/example-browser/?/init.lua")
require("example-browser.main")


love.load()
