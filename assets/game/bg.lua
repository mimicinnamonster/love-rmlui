-- Smoothly scrolling grid background
local bg = {}
local shader = nil

function bg.load()
  shader = love.graphics.newShader("game/bg.glsl")
  return bg
end

function bg.update(dt)
  if shader then
    shader:send("time", love.timer.getTime())
  end
end

function bg.draw()
  if not shader then return end
  local w, h = love.graphics.getDimensions()
  love.graphics.setShader(shader)
  love.graphics.setColor(1, 1, 1, 1)
  love.graphics.rectangle("fill", 0, 0, w, h)
  love.graphics.setShader()
end

function bg.getShader()
  return shader
end

return bg
