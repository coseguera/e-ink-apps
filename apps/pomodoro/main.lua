-- States: "setup" (pick the minutes), "running", "asking" (cancel?), "done".
local state = "setup"
local minutes = 25
local left = 0
local ago = 0

-- Turns itself off this many minutes after the time is up.
local OFF_AFTER = 30
-- One square per minute left, 10 per row, so 120 minutes fit in 12 rows.
local PER_ROW = 10
local SIZE = 36
local GAP = 8

local function drawSetup()
  clear()
  text(40, 60, "Pomodoro")
  text(40, 220, minutes .. " min")
  text(40, 640, "Left/Right: 10 min")
  text(40, 690, "Up/Down: 1 min")
  text(40, 740, "Confirm: start, Back: quit")
end

local function drawRunning()
  clear()
  for i = 0, left - 1 do
    local x = 24 + (i % PER_ROW) * (SIZE + GAP)
    local y = 100 + (i // PER_ROW) * (SIZE + GAP)
    rect(x, y, SIZE, SIZE)
  end
end

local function drawAsking()
  clear()
  text(40, 200, "Cancel the timer?")
  text(40, 280, "Confirm: yes")
  text(40, 330, "Back or Power: no")
end

local function drawDone()
  clear()
  text(40, 200, "Done " .. ago .. " min ago")
  text(40, 280, "Turns off after " .. OFF_AFTER .. " min")
  text(40, 740, "Back or Confirm: new timer")
end

local function toSetup()
  settimer(0)
  autooff(5)
  state = "setup"
  drawSetup()
end

local function setupButton(name)
  if name == "back" then
    quit()
    return
  elseif name == "power" then
    poweroff()
    return
  elseif name == "confirm" then
    state = "running"
    left = minutes
    autooff(0)
    settimer(60)
    drawRunning()
    return
  elseif name == "left" then
    minutes = minutes - 10
  elseif name == "right" then
    minutes = minutes + 10
  elseif name == "down" then
    minutes = minutes - 1
  elseif name == "up" then
    minutes = minutes + 1
  end
  minutes = math.max(1, math.min(120, minutes))
  drawSetup()
end

function start()
  drawSetup()
end

function button(name)
  if state == "setup" then
    setupButton(name)
  elseif state == "running" then
    if name == "back" or name == "confirm" or name == "power" then
      state = "asking"
      drawAsking()
    end
  elseif state == "asking" then
    if name == "confirm" then
      toSetup()
    elseif name == "back" or name == "power" then
      state = "running"
      drawRunning()
    end
  elseif state == "done" then
    if name == "back" or name == "confirm" then
      toSetup()
    elseif name == "power" then
      poweroff()
    end
  end
end

function timer()
  if state == "running" or state == "asking" then
    left = left - 1
    if left > 0 then
      -- The question stays up while asking; the squares catch up when it's answered.
      if state == "running" then drawRunning() end
      return
    end
    state = "done"
    ago = 0
  else
    ago = ago + 1
  end
  drawDone()
  if ago >= OFF_AFTER then poweroff() end
end
