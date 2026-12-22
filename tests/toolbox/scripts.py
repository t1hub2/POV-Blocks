# (name, description, text) -- the ready-made scripts of the Toolbox
SCRIPTS=[
("Spinner","Turns the part it is inside.","""-- Spins the part this script is inside.
SPEED = 3          -- degrees per frame; use a minus to spin the other way
while true do
  turn(self, "y", SPEED)
  wait()
end
"""),
("Kill Brick","Hurts the human a lot on touch.","""-- The human loses health quickly while touching this part.
DAMAGE = 100       -- health taken every moment (health runs 0 to 100)
while true do
  p = find("Player")
  if p ~= nil and touching(self, p) then
    damage(DAMAGE)
  end
  wait()
end
"""),
("Heal Pad","Heals the human while standing on it.","""-- Standing on this part heals the human a little every moment.
AMOUNT = 1
while true do
  p = find("Player")
  if p ~= nil and touching(self, p) and health() < 100 then
    heal(AMOUNT)
  end
  wait()
end
"""),
("Bounce Pad","Launches the human into the air.","""-- Throws the human up when touching this part.
POWER = 17         -- 10 is a normal jump; much above 20 hurts when landing
while true do
  p = find("Player")
  if p ~= nil and touching(self, p) then
    jump(p, POWER)
    wait(0.4)
  end
  wait()
end
"""),
("Disappearing Block","Fades away when touched, then returns.","""-- Touch it and it fades; it comes back after a few seconds.
DELAY = 0.5        -- seconds before it fades
GONE = 3           -- seconds it stays gone
while true do
  p = find("Player")
  if p ~= nil and touching(self, p) then
    wait(DELAY)
    self.transparency = 90
    self.cancollide = false
    wait(GONE)
    self.transparency = 0
    self.cancollide = true
  end
  wait()
end
"""),
("Moving Platform","Slides back and forth.","""-- Slides this (anchored) part along x, back and forth.
DISTANCE = 6       -- how far it goes
STEP = 0.08        -- speed
dir = 1
while true do
  n = floor(DISTANCE / STEP)
  for i = 1, n do
    move(self, STEP * dir, 0, 0)
    wait()
  end
  dir = -dir
end
"""),
("Automatic Door","Slides up when the human is near.","""-- Put it inside a door part: the door rises when the human comes close.
RANGE = 7
HEIGHT = 3
home = self.y
open = false
while true do
  p = find("Player")
  near = p ~= nil and distance(self, p) < RANGE
  if near and not open then
    for i = 1, 20 do
      self.y += HEIGHT / 20
      wait()
    end
    open = true
  elseif open and not near then
    for i = 1, 20 do
      self.y -= HEIGHT / 20
      wait()
    end
    self.y = home
    open = false
  end
  wait()
end
"""),
("Welcome Sign","Says something when the human is near.","""-- Shows a message when the human comes close.
MESSAGE = "Welcome!"
RANGE = 8
shown = false
while true do
  p = find("Player")
  if p ~= nil then
    d = distance(self, p)
    if d < RANGE and not shown then
      say(MESSAGE)
      shown = true
    end
    if d > RANGE + 3 then shown = false end
  end
  wait(0.2)
end
"""),
("Day Night Cycle","Runs the clock of the sky.","""-- Makes time pass in the world. 0 is midnight, 12 is noon.
SPEED = 0.01       -- hours per frame
t = lighting.time
while true do
  t += SPEED
  if t >= 23.9 then t = 0 end
  lighting.time = t
  wait()
end
"""),
("Teleport Pad","Sends the human to a part called Destination.","""-- Name another part "Destination": touching this part moves the human there.
dest = find("Destination")
while true do
  p = find("Player")
  if p ~= nil and dest ~= nil and touching(self, p) then
    p.x = dest.x
    p.y = dest.y + 3
    p.z = dest.z
    wait(1)
  end
  wait()
end
"""),
("Coin","Vanishes when touched.","""-- A pickup: touch it and it is gone.
TEXT = "Collected!"
while true do
  p = find("Player")
  if p ~= nil and touching(self, p) then
    say(TEXT)
    self.transparency = 90
    self.cancollide = false
    while true do wait(1) end
  end
  turn(self, "y", 4)
  wait()
end
"""),
("Tool Swing Message","For a Tool: reacts when swung.","""-- Put this inside a Tool (Insert > Tool).
while true do
  if self.activated then
    say("Swish!")
  end
  wait(0.05)
end
"""),
]
