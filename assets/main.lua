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
    btn:AddEventListener("mousedown", function(event)
      event:StopPropagation()
    end)
    btn:AddEventListener("click", function(event)
      event:StopPropagation()
      btn.inner_rml = "hello"
      print("RmlUI: hello-btn clicked (blocked from Love)")
    end)
  end

  local pass_btn = ui:GetElementById("pass-btn")
  if pass_btn then
    pass_btn:AddEventListener("click", function()
      pass_btn.inner_rml = "passed!"
      print("RmlUI: pass-btn clicked (reaches Love)")
    end)
  end
end

ui:Show()
love:run()
