-- floats up and down until the player gets it
local base = self.y

function update(dt)
  self.y = base + math.sin(time() * 3 + self.x) * 0.15
end

function touch(other)
  if other.name == "player" and not game.over then
    game.score = game.score + 1
    self:destroy()
  end
end
