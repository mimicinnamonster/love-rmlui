require "love"
require "rmlui"
require "assets.demo.vardump"

i = 1

function love.draw()
  i = i + 1
  love.graphics.draw(img, 0, i%100)
end

function love.update()
  fps.inner_rml = tostring(love.timer.getFPS()) .. " fps"
end

function love.load()
  -- love.handlers["resize"] = function()
  --   print('resize')
  --   w, h = love.window.getMode()
  --   rmlui.dimensions.x = w
  --   rmlui.dimensions.y = h
  --   rmlui:Update()
  --   vardump({w,h})
  -- end
  -- love.createhandlers()
  rmlui:WithLove()
  img = love.graphics.newImage("demo/map.jpg")
  ui = rmlui:LoadDocument("assets/demo/index.rml")
  ui:Show() fps = ui:QuerySelector("#fps")
end

love:run()
