local presses = 0

function start()
  text(40, 200, "Hello from Lua")
  text(40, 280, "Press a button")
end

function button(name)
  if name == "back" then
    quit()
    return
  elseif name == "power" then
    poweroff()
    return
  end
  presses = presses + 1
  clear()
  text(40, 200, "Hello from Lua")
  text(40, 280, "Pressed " .. name .. " (" .. presses .. ")")
end
