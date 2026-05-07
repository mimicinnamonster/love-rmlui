require "love"
require "rmlui"

function love:load()
  rmlui:WithLove()

  local currentPath = love.filesystem.getRequirePath()
  love.filesystem.setRequirePath(currentPath .. ";example-browser/?.lua;example-browser/?/init.lua")
  require("example-browser.main")

  love.load()
end

local ui = rmlui:LoadDocument("assets/index.rml")

if ui then
  local btn = ui:GetElementById("hello-btn")
  if btn then
    btn:AddEventListener("click", function()
      btn.inner_rml = "hello"
    end)
  end
end

ui:Show()
love:run()
