-- Shows todo.md from the app's folder. Up/Down move between tasks, Confirm ticks or unticks one.
-- A task is a line like "- [ ] text" or "- [x] text". Other lines are shown as they are.
local FILE = "todo.md"
-- Rows that fit on the screen. Longer files are cut off (see #24).
local ROWS = 18
local TOP = 60
local ROW = 42

-- The whole file. A tick only changes one character in it, so the rest is saved as it was.
local file
-- The shown lines: {label = what to draw, mark = where its space or x is in file, nil if it's not a task}.
local lines = {}
-- The line with the pointer, nil if no task is shown.
local selected

local function parse()
  local pos = 1
  while pos <= #file and #lines < ROWS do
    local eol = file:find("\n", pos, true) or #file + 1
    local line = file:sub(pos, eol - 1):gsub("\r$", "")
    local before, mark, rest = line:match("^(%s*[-*+] %[)([ xX])%](.*)$")
    if mark then
      lines[#lines + 1] = {label = "[" .. mark .. "]" .. rest, mark = pos + #before}
    else
      lines[#lines + 1] = {label = line}
    end
    pos = eol + 1
  end
end

local function draw()
  clear()
  if not file or #lines == 0 then
    text(40, 200, file and FILE .. " is empty" or "No " .. FILE)
    text(40, 260, "Put your list in this")
    text(40, 300, "app's folder on the card")
    return
  end
  for i, line in ipairs(lines) do
    local y = TOP + (i - 1) * ROW
    if i == selected then text(12, y, ">") end
    text(44, y, line.label)
  end
end

-- The next task from the selected one, going by step (1 or -1), or the selected one if there's none.
local function nextTask(step)
  local i = selected + step
  while lines[i] do
    if lines[i].mark then return i end
    i = i + step
  end
  return selected
end

local function toggle()
  local line = lines[selected]
  local mark = file:sub(line.mark, line.mark) == " " and "x" or " "
  file = file:sub(1, line.mark - 1) .. mark .. file:sub(line.mark + 1)
  line.label = "[" .. mark .. line.label:sub(3)
  writefile(FILE, file)
end

function start()
  file = readfile(FILE)
  if file then parse() end
  for i, line in ipairs(lines) do
    if line.mark then
      selected = i
      break
    end
  end
  draw()
end

function button(name)
  if name == "back" then
    quit()
  elseif name == "power" then
    poweroff()
  elseif selected and (name == "up" or name == "down") then
    local i = nextTask(name == "up" and -1 or 1)
    if i ~= selected then
      selected = i
      draw()
    end
  elseif selected and name == "confirm" then
    toggle()
    draw()
  end
end
