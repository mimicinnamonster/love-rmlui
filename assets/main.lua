require "love"
require "rmlui"

-- Load RmlUi document and set up event handlers.
local doc = rmlui:LoadDocument("assets/index.rml")
doc:Show()
print("rmlui document loaded: " .. tostring(doc))
if doc then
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


function love:load()
  rmlui:WithLove()

  -- Add example-browser to Love2D's require search path.
  local currentPath = love.filesystem.getRequirePath()
  love.filesystem.setRequirePath(currentPath .. ";example-browser/?.lua;example-browser/?/init.lua")

  -- Load the Example Browser module.  This overwrites love.load with
  -- example-browser's own version — call it immediately so the list
  -- and callbacks get initialised.
  require("example-browser.main")

  -- Call example-browser's loader (set by example-browser.main).
  love.load()
end

-- Start LOVE's boot process + event loop.
love:run()
