# level files

One entity per line: `kind x y z key=value ...`. `#` starts a comment, `-z` is
forward and positions are centres. Press R in the game to reload the level.

| kind | keys |
|---|---|
| `player` | |
| `goal` | opens once every gem is collected |
| `gem` | |
| `platform` | `size=x,y,z` `color=r,g,b`, plus the moving keys |
| `crate` | `size=x,y,z` `mass` |
| `hazard` | `size=x,y,z`, plus the moving keys |
| `waypoint` | a step for the bot: `jump=1`, `board=1` or `ride=1` |

Moving keys: `to=x,y,z` is the other end, `speed` in units per second, `pause`
is the rest at each end in seconds.

`board` waits until the moving platform rests at the waypoint, then rolls on.
`ride` stays on it until it gets to the waypoint. Both use the centre of the
platform at that end as their position.
