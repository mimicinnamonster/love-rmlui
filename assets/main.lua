require "love"
require "rmlui"

function love:load()
  rmlui:WithLove()
  require "love2d-community.main"
  love.setDeprecationOutput(false)
end

local ui = rmlui:LoadDocument("assets/ui/index.rml")
if ui then
  local btn = ui:GetElementById("hello-btn")
  if btn then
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
