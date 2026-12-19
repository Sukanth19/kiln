-- rolls towards the player, a bit faster with every coin
function update(dt)
  local player = find("player")
  if not player or game.over then return end
  local speed = 3 + 0.5 * game.score
  local far = math.max(distance(self, player), 0.1)
  self.vx = self.vx + (player.x - self.x) / far * speed * dt
  self.vz = self.vz + (player.z - self.z) / far * speed * dt
end
