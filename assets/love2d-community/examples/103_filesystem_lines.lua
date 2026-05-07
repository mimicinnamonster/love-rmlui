-- Example: Drawing Graphical Lines
-- Demonstrates love.graphics.line() with various styles

local points = {}
local NUM_LINES = 50
local t = 0

function love.load()
	-- Pre-generate points for a sine wave pattern
	love.graphics.setLineStyle("smooth")
	love.graphics.setLineWidth(2)
end

function love.update(dt)
	t = t + dt * 0.5
end

function love.draw()
	-- Draw a grid of radiating lines from center
	local cx, cy = 400, 300
	local radius = 250

	love.graphics.setLineWidth(1)
	for i = 0, 35 do
		local angle = i * (math.pi * 2 / 36) + t * 0.1
		local r = radius * (0.6 + 0.4 * math.sin(angle * 3 + t))
		local x2 = cx + math.cos(angle) * r
		local y2 = cy + math.sin(angle) * r

		-- Color each line based on angle
		local hue = i / 36
		love.graphics.setColor(hue, 0.7, 1.0 - hue, 0.6)
		love.graphics.line(cx, cy, x2, y2)
	end

	-- Draw a sine wave
	love.graphics.setLineWidth(3)
	love.graphics.setColor(1, 0.3, 0.5, 0.9)

	local sine_points = {}
	for i = 0, 100 do
		local x = 50 + i * 7
		local y = 400 + math.sin((i * 0.1) + t * 2) * 80
		table.insert(sine_points, x)
		table.insert(sine_points, y)
	end
	love.graphics.line(sine_points)

	-- Draw spinning diamond/square outline
	love.graphics.setLineWidth(2.5)
	local s = 120
	local angle = t * 0.8
	local cos_a, sin_a = math.cos(angle), math.sin(angle)
	local diamond = {
		cx + cos_a * s,    cy + sin_a * s,        -- top-right
		cx + sin_a * s,    cy - cos_a * s,        -- bottom-right
		cx - cos_a * s,    cy - sin_a * s,        -- bottom-left
		cx - sin_a * s,    cy + cos_a * s,        -- top-left
		cx + cos_a * s,    cy + sin_a * s,        -- back to start (closed)
	}

	love.graphics.setColor(0.2, 0.8, 1.0, 0.8)
	love.graphics.line(diamond)

	-- Draw a dashed-line circle effect using short line segments
	love.graphics.setLineWidth(1.5)
	love.graphics.setColor(1, 1, 0.3, 0.5)
	local segments = 24
	local dash_skip = t * 60 % 360
	for i = 0, segments - 1 do
		local a1 = (i / segments) * math.pi * 2
		local a2 = ((i + 0.4) / segments) * math.pi * 2
		local r = 200
		local x1 = cx + math.cos(a1 + dash_skip) * r
		local y1 = cy + math.sin(a1 + dash_skip) * r
		local x2 = cx + math.cos(a2 + dash_skip) * r
		local y2 = cy + math.sin(a2 + dash_skip) * r
		love.graphics.line(x1, y1, x2, y2)
	end

	-- Reset color
	love.graphics.setColor(1, 1, 1)
end
