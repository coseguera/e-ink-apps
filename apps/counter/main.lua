local count = 0

local function draw()
  clear()
  text(40, 200, "Counter")
  text(40, 280, tostring(count))
  text(40, 360, "Up/Down to change, Back to quit")
end

function start()
  orientation("landscape")
  draw()
end

function button(name)
  if name == "back" then
    quit()
  elseif name == "power" then
    poweroff()
  elseif name == "up" then
    count = count + 1
    draw()
  elseif name == "down" then
    count = count - 1
    draw()
  end
end
