-- rolls the ball and keeps the camera on it
local push, jump = 16, 7

function update(dt)
  if not game.over then
    if key("a") or key("left") then self.vx = self.vx - push * dt end
    if key("d") or key("right") then self.vx = self.vx + push * dt end
    if key("w") or key("up") then self.vz = self.vz - push * dt end
    if key("s") or key("down") then self.vz = self.vz + push * dt end
    if pressed("space") and self.grounded then self.vy = jump end
  end
  camera(self.x * 0.6, 10, self.z * 0.6 + 11, self.x * 0.8, 0, self.z * 0.8)
end

function touch(other)
  if other.name == "hunter" then game.lose("CAUGHT") end
end
