-- places the coins, counts the time and shows the score
local goal, seconds = 8, 45

game.score = 0
game.over = false

function game.lose(why)
  if game.over then return end
  game.over, game.message = true, why
  sound("lose")
end

function start()
  for i = 1, goal do
    local angle = i / goal * math.pi * 2
    spawn("sphere", math.cos(angle) * 6.5, 0.8, math.sin(angle) * 6.5, {
      radius = 0.35, trigger = true, color = {1, 0.8, 0.2}, glow = 0.5, name = "coin", script = "coin",
    })
  end
end

function update(dt)
  if pressed("r") then restart() end
  if game.over then return end
  seconds = seconds - dt
  if game.score == goal then
    game.over, game.won, game.message = true, true, "YOU GOT THEM ALL"
    sound("win")
  elseif seconds <= 0 then
    game.lose("TIME IS UP")
  end
end

function draw()
  text(0.02, 0.03, 1.5, "COINS " .. game.score .. "/" .. goal)
  text(0.98, 0.03, 1.5, string.format("%.0f", math.max(seconds, 0)))
  if game.over then
    if game.won then text(0.5, 0.4, 4, game.message, 1, 0.8, 0.3)
    else text(0.5, 0.4, 4, game.message, 1, 0.4, 0.3) end
    text(0.5, 0.55, 1.5, "PRESS R TO PLAY AGAIN")
  end
end
