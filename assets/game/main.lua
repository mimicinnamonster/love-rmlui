
-- -------------------------------------------------------------------
-- Water shader background
-- -------------------------------------------------------------------
local water = require "game.water"

-- Customize water parameters for realistic ocean/lake look
water.config.shallowColor  = { 0.15, 0.55, 0.80, 1.0 }
water.config.deepColor     = { 0.01, 0.08, 0.30, 1.0 }
water.config.foamColor     = { 0.85, 0.90, 0.97, 1.0 }
water.config.waveSpeed     = 1.2
water.config.waveAmplitude = 1.0
water.config.foamHeight    = 0.06

water.load()

-- -------------------------------------------------------------------
-- RmlUI integration
-- -------------------------------------------------------------------
local ui = rmlui:LoadDocument("assets/game/index.rml")

if ui then
  local btn = ui:GetElementById("hello-btn")
  if btn then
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
