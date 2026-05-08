-- Smoothly scrolling grid background
local water = {}
local shader = nil

function water.load()
  shader = love.graphics.newShader("game/water.glsl")
  return water
end

function water.update(dt)
  if shader then
    shader:send("time", love.timer.getTime())
  end
end

function water.draw()
  if not shader then return end
  local w, h = love.graphics.getDimensions()
  love.graphics.setShader(shader)
  love.graphics.setColor(1, 1, 1, 1)
  love.graphics.rectangle("fill", 0, 0, w, h)
  love.graphics.setShader()
end

function water.getShader()
  return shader
end

return water
