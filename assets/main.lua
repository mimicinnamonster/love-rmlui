function love.load()
    print("LÖVE loaded successfully!")
end

function love.update(dt)
end

function love.draw()
    love.graphics.setColor(1, 0, 0)
    love.graphics.rectangle("fill", 100, 100, 200, 200)
    love.graphics.setColor(1, 1, 1)
    love.graphics.print("Rendering a rectangle using Love on an external window!", 10, 10)
end
