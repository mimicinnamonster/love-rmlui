require "assets.demo.main"

-- require "love"
-- require "rmlui"

-- fps = nil

-- function love:load()
--   rmlui:WithLove()

--   love.setDeprecationOutput(false)
--   require "love2d-community.main"

--   local ui = rmlui:LoadDocument("assets/ui/index.rml")
--   local btn = ui:GetElementById("hello-btn")

--   if btn then
--     btn:AddEventListener("click", function(event)
--       event:StopPropagation()
--       btn.inner_rml = "hello"
--       print("RmlUI: hello-btn clicked (blocked from Love)")
--     end)
--   end
--   local pass_btn = ui:GetElementById("pass-btn")
--   if pass_btn then
--     pass_btn:AddEventListener("click", function()
--       pass_btn.inner_rml = "passed!"
--       print("RmlUI: pass-btn clicked (reaches Love)")
--     end)
--   end
--   ui:Show()

--   fps = ui:QuerySelector("#fps")
-- end

-- function love:draw()
--   fps.inner_rml = tostring(love.timer.getFPS()) .. " fps"
-- end

-- love:run()
