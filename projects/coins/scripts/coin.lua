-- floats up and down until the player gets it
local base = self.y

function update(dt)
  self.y = base + math.sin(time() * 3 + self.x) * 0.15
end

function touch(other)
  if other.name == "player" and not game.over then
    game.score = game.score + 1
    sound("coin", 0.7, 1 + game.score * 0.05)  -- a bit higher every time
    burst(self.x, self.y, self.z, {count = 24, color = {1, 0.75, 0.2}, speed = 4, size = 0.11, glow = true})
    self:destroy()
  end
end
