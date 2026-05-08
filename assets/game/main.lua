-- -------------------------------------------------------------------
-- Water shader background (scrolling grid pattern)
-- -------------------------------------------------------------------
local water = require "game.water"
water.load()

-- -------------------------------------------------------------------
-- RmlUI integration
-- -------------------------------------------------------------------
local ui = rmlui:LoadDocument("assets/game/index.rml")

if ui then
  local btn = ui:GetElementById("hello-btn")
  if btn then
    btn:AddEventListener("mousemove", function(event) event:StopPropagation() end)
    btn:AddEventListener("mousedown", function(event) event:StopPropagation() end)
    btn:AddEventListener("click", function(event)
      event:StopPropagation()
      btn.inner_rml = "hello"
    end)
  end

  local pass_btn = ui:GetElementById("pass-btn")
  if pass_btn then
    pass_btn:AddEventListener("click", function()
      pass_btn.inner_rml = "passed!"
    end)
  end
end

ui:Show()
