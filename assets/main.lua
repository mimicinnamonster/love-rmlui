require "love"
require "rmlui"

local water

function love:load()
  rmlui:WithLove()

  require "game.main"
  water = require "game.water"
end

function love:update(dt)
  if water then
    water.update(dt)
  end
end

function love:draw()
  if water then
    water.draw()
  end
end

love:run()
