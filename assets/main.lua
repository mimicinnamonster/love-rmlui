-- LOVE + RmlUI Integration
--
-- LOVE and RmlUi are lazily initialised by requiring them.
-- love:run_loop() handles the boot process (conf, init, window creation)
-- and then enters the event loop.
--
-- After the window is created, rmlui_init() is called automatically so you
-- can load RmlUi documents and set up game code here.

require "love"
require "rmlui"

-- RmlUi initialisation: called by C++ after love:run_loop() creates the
-- window.  At this point love.filesystem, love.graphics, etc. are fully
-- initialised and the rmlui_context global exists.
function rmlui_init()
    -- Add example-browser to Love2D's require search path.
    local currentPath = love.filesystem.getRequirePath()
    love.filesystem.setRequirePath(currentPath .. ";example-browser/?.lua;example-browser/?/init.lua")

    -- Load the Example Browser module (defines exf global and sets up
    -- love callbacks like love.load, love.draw, love.update, etc.).
    require("example-browser.main")

    -- Load the RmlUi document and set up event handlers.
    local doc = rmlui_context:LoadDocument("assets/index.rml")
    print("rmlui document loaded: " .. tostring(doc))
    if doc then
        doc:Show()
        local btn = doc:GetElementById("hello-btn")
        print("rmlui hello-btn found: " .. tostring(btn))
        if btn then
            btn:AddEventListener("click", function()
                print("rmlui button clicked!")
                local status = doc:GetElementById("status")
                if status then
                    status.inner_rml = "\240\159\145\139 hello from RmlUi!"
                end
            end)
        end
    end
end

-- Start LOVE's boot process + event loop.
love:run_loop()
