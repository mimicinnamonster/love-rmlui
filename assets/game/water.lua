-- Realistic water shader module
-- Multi-layer Gerstner waves, noise-based ripples, animated foam, caustics

local water = {}
local shader = nil
local noiseTexture = nil

-- Default configuration
water.config = {
    shallowColor = { 0.15, 0.55, 0.80, 1.0 },
    deepColor    = { 0.01, 0.08, 0.30, 1.0 },
    foamColor    = { 0.85, 0.90, 0.97, 1.0 },
    waveSpeed    = 1.2,
    waveAmplitude = 1.0,
    foamHeight   = 0.06,
}

--- Generate a high-quality noise texture with 3 channels of different Perlin noise
-- R channel: large-scale smooth noise (for wave detail)
-- G channel: medium-scale noise (for foam texture)
-- B channel: fine detail noise (for caustic patterns)
local function generateNoiseTexture(width, height)
    width = width or 128
    height = height or 128

    local imgData = love.image.newImageData(width, height)

    for y = 0, height - 1 do
        for x = 0, width - 1 do
            local nx = x / width
            local ny = y / height

            -- R: large-scale wave noise (2 octaves)
            local r = (
                love.math.perlinNoise(nx * 2.0 + 0.5, ny * 2.0 + 0.5) * 0.6 +
                love.math.perlinNoise(nx * 4.0 + 10.0, ny * 4.0 + 10.0) * 0.3 +
                love.math.perlinNoise(nx * 8.0 + 20.0, ny * 8.0 + 20.0) * 0.15
            )
            r = r * 0.8 + 0.5 -- normalize to ~0..1
            r = math.max(0.0, math.min(1.0, r))

            -- G: medium foam noise
            local g = (
                love.math.perlinNoise(nx * 3.0 + 100.0, ny * 3.0 + 100.0) * 0.5 +
                love.math.perlinNoise(nx * 6.0 + 200.0, ny * 6.0 + 200.0) * 0.3 +
                love.math.perlinNoise(nx * 12.0 + 300.0, ny * 12.0 + 300.0) * 0.2
            )
            g = g * 0.5 + 0.5
            g = math.max(0.0, math.min(1.0, g))

            -- B: fine caustic noise (high frequency)
            local b = (
                love.math.perlinNoise(nx * 5.0 + 400.0, ny * 5.0 + 400.0) * 0.4 +
                love.math.perlinNoise(nx * 10.0 + 500.0, ny * 10.0 + 500.0) * 0.35 +
                love.math.perlinNoise(nx * 20.0 + 600.0, ny * 20.0 + 600.0) * 0.25
            )
            b = b * 0.5 + 0.5
            b = math.max(0.0, math.min(1.0, b))

            imgData:setPixel(x, y, r, g, b, 1.0)
        end
    end

    return love.graphics.newImage(imgData)
end

--- Initialize the water shader
function water.load(maskWidth, maskHeight)
    -- Generate the noise texture procedurally
    noiseTexture = generateNoiseTexture(maskWidth, maskHeight)
    noiseTexture:setWrap("repeat", "repeat")

    -- Load the shader
    shader = love.graphics.newShader("game/water.glsl")

    -- Send initial uniforms
    shader:send("noiseTex", noiseTexture)
    shader:send("shallowColor", water.config.shallowColor)
    shader:send("deepColor", water.config.deepColor)
    shader:send("foamColor", water.config.foamColor)
    shader:send("waveSpeed", water.config.waveSpeed)
    shader:send("waveAmplitude", water.config.waveAmplitude)
    shader:send("foamHeight", water.config.foamHeight)
    shader:send("time", 0)

    return water
end

--- Update uniforms each frame
function water.update(dt)
    if not shader then return end

    shader:send("time", love.timer.getTime())
end

--- Draw full-screen water background
function water.draw()
    if not shader then return end

    local w, h = love.graphics.getDimensions()

    love.graphics.setShader(shader)
    love.graphics.setColor(1, 1, 1, 1)
    love.graphics.rectangle("fill", 0, 0, w, h)
    love.graphics.setShader()
end

--- Set a shader parameter at runtime
function water.set(key, value)
    water.config[key] = value
    if shader then
        shader:send(key, value)
    end
end

function water.getShader()
    return shader
end

return water
