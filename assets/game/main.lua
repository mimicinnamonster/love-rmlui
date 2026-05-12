-- Ogg Theora video playing full screen in a loop
local video = love.graphics.newVideo("game/animation.ogg")
local vw, vh = 480, 230
video:play()

function love.update(dt)
  -- Loop the video when it finishes:
  if not video:isPlaying() then
    video:seek(0)
    video:play()
  end
end

function love.draw()
  local w, h = love.graphics.getDimensions()
  local scale = math.max(w / vw, h / vh)
  local ox, oy = (w - vw * scale) / 2, (h - vh * scale) / 2
  love.graphics.setColor(1, 1, 1, 1)
  love.graphics.draw(video, ox, oy, 0, scale, scale)
end
