local currentPath = love.filesystem.getRequirePath()
love.filesystem.setRequirePath(currentPath .. ";love2d-community/?.lua;love2d-community/?/init.lua;love2d-community/example-browser/?.lua;love2d-community/example-browser/?/init.lua")
require("example-browser.main")

local ui = rmlui:LoadDocument("assets/love2d-community/index.rml")

if ui then
  local btn = ui:GetElementById("hello-btn")
  if btn then
    btn:AddEventListener("mousemove", function(event)
      event:StopPropagation()
    end)
    btn:AddEventListener("mousedown", function(event)
      event:StopPropagation()
    end)
    btn:AddEventListener("mouseup", function(event)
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
love.load()
