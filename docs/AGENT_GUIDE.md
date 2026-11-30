# Making games with Lanternloom: guide for AI agents

You are building a game for **Lanternloom**, a tile-based adventure/RPG engine similar to RPG Maker. A game is a **folder of plain-text files plus PNG and audio files**. You write those files directly. You don't need the editor. Afterwards you check your work by running the engine headless, which prints parse warnings and saves screenshots.

To use this guide, copy it into a game project as `CLAUDE.md` or `AGENTS.md`, or point the agent at it.

`README.md` in the engine repo is the full reference. This guide covers what you need to make a working game, and the mistakes agents usually make.

---

## 1. Workflow

1. **Plan** the game in a few lines: premise, maps and how they connect, characters, items, quests, and the flags and variables that track progress. Keep the first version small: 2–4 maps, one main quest, one or two side quests.
2. **Create the project folder** (§2).
3. **Write the data files**: `data/game.txt`, `data/items.txt`, `data/quests.txt`, optionally `data/status.txt`.
4. **Write the maps** (§4) one at a time. Write each map's events and scripts (§5–6) together with its tiles.
5. **Verify** after every map (§10): zero warnings, then a screenshot, which you look at.
6. **Play through the logic on paper**: for every flag you test, make sure some script sets it. For every `take` or `has`, make sure the item is given somewhere. For every warp, make sure there's a way back.
7. Optionally **export** (§11).

Engine binaries (built with `cmake -S . -B build && cmake --build build` in the engine repo):

- `build/lanternloom`: the game.
- `build/lanternloom-editor`: the editor; also used for headless export.

Below, `$LL` is the engine repo and `$GAME` is your project folder.

---

## 2. Project layout and bootstrapping

```
$GAME/
  data/game.txt        required: title, start map
  data/items.txt       item definitions (may be just a comment)
  data/quests.txt      optional
  data/status.txt      optional
  data/templates.txt   optional, editor-only event templates
  maps/<id>.map        one file per map; <id> is the file name
  tilesets/world.tileset + world.png
  sprites/*.png        character sheets, objects, items.png, faces/
  audio/music/*.qoa|ogg|mp3|wav
  audio/sfx/*.wav|...
  saves/               written by the game; never create or edit it
```

**The fastest correct start is copying the sample's assets.** They include the full tileset, sprites, faces, music and sounds:

```sh
mkdir -p "$GAME"
cp -R "$LL/assets/"{data,maps,tilesets,sprites,audio} "$GAME/"
rm "$GAME"/maps/*.map            # write your own maps
# then rewrite data/game.txt, data/items.txt, data/quests.txt, data/status.txt
```

Required minimum: `data/game.txt`, at least one map, `tilesets/world.tileset` and `world.png`, and `sprites/player.png` (the player's sheet; the name is fixed).

Identifiers (map IDs, item IDs, flags, variables, event names, quest IDs) must be short (under 32 characters), use no spaces, and should stay to `a-z 0-9 _`. Map IDs must be unique **ignoring case**.

---

## 3. `data/game.txt`

```
title Moonwell
subtitle A short mystery
id Moonwell                 # save-folder name for exported builds; set it and keep it stable
start village               # map where New Game begins (at that map's `start` line)
titlemap village            # optional: scrolls behind the title screen
titlemusic title            # optional: audio/music/<name>.*
sound_text blip
sound_cursor cursor
sound_confirm confirm
sound_cancel cancel
icon chest                  # optional: sprites/<icon>.png as the app icon
```

---

## 4. Maps (`maps/<id>.map`)

```
title Moonwell Village       # shown on entry
parent world                 # optional: editor tree only
tileset world
music village                # optional; `music none` = silence; omit = keep current track
start 8 8 down               # player start when New Game begins here (only needed on the start map)

layer ground
....................
....................
end

layer decor
--------------------
--------------------
end

layer overhead
--------------------
--------------------
end

warp 5 4 house 4 6 up        # stepping on (5,4) -> map "house" at (4,6), facing up

event Elder 3 1
  sprite elder
  say Hello!
end
```

**Grid rules**

- **One character per tile.** `-` or a space means "no tile". Coordinates are `x` (column, from 0) and `y` (row, from 0), counted from the top-left.
- **Every row of every layer must be the same width, and every layer the same height.** The map size is taken from the layers. Count carefully; generating rows with a script is safer than typing them by hand.
- The maximum map size is 128×128. A screen shows 20×15 tiles (320×240 px), and maps smaller than that are centered. Good sizes: 20×15 for interiors and up to about 40×30 for towns.
- **Empty ground means impassable black void.** Fill every walkable cell of the ground layer.
- A tile is blocked if a tile on **any** layer is solid, unless a `bridge` tile sits above it.
- Surround the playable area with solid tiles (trees `T`, walls `#`, water `~`) so the player can't walk off into nothing. The map edge also blocks movement.

**The three layers**

| Layer | Drawn | Use for |
|---|---|---|
| `ground` | first, opaque | grass, floors, paths, water, walls, roofs |
| `decor` | above ground, below characters | furniture, fences, trees, flowers, rugs, bridges, and the *bottom* of tall objects |
| `overhead` | above characters | the *top* of tall objects (tree canopies, lamp tops), so characters walk behind them |

### 4.1 `world` tileset characters

✓ marks a solid tile.

**Autotiles.** Paint whole areas with one character and the edges draw themselves. Use blobs at least 2×2 for the best look.

| Char | Tile | Layer |
|---|---|---|
| `~` | water with banks (animated) ✓ | ground |
| `=` | dirt path | ground |
| `s` | sand | ground |
| `:` | bare earth | ground |
| `c` | cobblestone | ground |
| `%` | tilled soil | ground |
| `R` | red roof ✓ | ground |
| `Q` | slate roof ✓ | ground |
| `r` | rug | decor |
| `h` | hedge ✓ | decor |
| `"` | tall grass | decor |
| `^` | rocky cliff ✓ | decor |

**Ground**

| Char | Tile |
|---|---|
| `.` | grass (random variants) |
| `f` | wood floor |
| `_` | stone floor |
| `S` | stone stairs |

**Walls** (ground layer)

| Char | Tile | Char | Tile |
|---|---|---|---|
| `#` | stone wall ✓ | `n` | log wall ✓ |
| `w` | stone wall with window ✓ | `W` | log wall with window ✓ |
| `D` | door in stone wall | `d` | door in log wall |
| `I` | interior back wall ✓ | | |

**Decor**

| Char | Tile | Char | Tile | Char | Tile |
|---|---|---|---|---|---|
| `,` | flowers | `F` | fence, horizontal ✓ | `j` | jar ✓ |
| `'` | grass tufts | `E` | fence, vertical ✓ | `M` | hay bale ✓ |
| `o` | rock ✓ | `G` | gravestone ✓ | `&` | firewood ✓ |
| `b` | bush ✓ | `*` | wheat | `v` | lily pad (over water) |
| `k` | stump ✓ | `u` | well ✓ | `m` | mushrooms |
| `T` | small tree ✓ | `K` | barrel ✓ | `+` | bridge, east-west (walkable over water) |
| `x` | crate ✓ | | | `\|` | bridge, north-south (walkable over water) |

**Two tiles tall.** The bottom goes on decor and the top goes on overhead, in the row directly above.

| Bottom (decor) | Top (overhead) | Object |
|---|---|---|
| `Y` ✓ | `O` | tall tree |
| `P` ✓ | `A` | pine |
| `L` ✓ | `l` | lamp post |

**Furniture** (decor, all solid)

| Char | Tile | Char | Tile |
|---|---|---|---|
| `X` | table | `V` | fireplace (animated) |
| `C` | chair | `U` | dresser |
| `B` | bookshelf | `H` | counter |
| `p` | potted plant | `q` | cauldron |
| `Z` | bed, head end | `z` | bed, foot end (directly below `Z`) |

### 4.2 Building recipes

**A house exterior** (ground layer). The roof sits on top of a row of wall, and the door goes in the wall:

```
RRRRR
RRRRR
#wDw#
```

**An interior** (ground layer, 10×8). Wall all around, a back wall face, floor inside, and the exit door in the bottom wall:

```
##########
#IIIIIIII#
#ffffffff#
#ffffffff#
#ffffffff#
#ffffffff#
#ffffffff#
####D#####
```

Put furniture on decor, in front of the `I` row. Beds take two rows: `Z` above `z`.

**Doors are two warps.** The outside door tile warps in, and the inside door tile warps back out. Make each warp land the player one tile *in front of* the other door, facing away from it. If they landed on the door they would warp straight back.

```
# village.map: door at (5,4); the player arrives inside just above the house's door (4,7)
warp 5 4 house 4 6 up
# house.map: door at (4,7); the player arrives outside just below the village door (5,4)
warp 4 7 village 5 5 down
```

**Water with a crossing.** Paint `~` on ground, then put `+` (east-west) or `|` (north-south) on decor across it.

**Tall trees.** `Y` on decor at (x, y) and `O` on overhead at (x, y−1).

---

## 5. Events

```
event Name X Y             # unique per map; underscores display as spaces ("Old_Man" -> "Old Man")
  sprite elder             # character sheet sprites/elder.png (faces you when spoken to)
  image chest              # OR a single static image sprites/chest.png; neither = invisible
  face down|left|right|up
  trigger action|touch|auto  # action = talk (default); touch = step on/bump; auto = runs on map entry
  passable                 # can be walked through
  wander 3                 # random walking within 3 tiles of its start
  route right*3 wait 1 left*3 wait 1   # loops forever
  speed 2                  # tiles/sec (default 3)
  hideif some_flag         # doesn't exist while the condition is true
  showif other_flag        # doesn't exist until the condition is true
  # ...script commands...
end
```

- Events are solid unless `passable`. Invisible `touch` triggers (no sprite) should be `passable`.
- At most **64 events per map** and **64 commands per script**, counting every line in every branch. Split long scenes across several events, or use flags to chain them.
- `trigger auto` events run every time the player arrives. Always guard them with `hideif <flag>` and `set <flag>` at the end, or they repeat forever.
- A cutscene event usually sits at `0 0` with `passable` and `trigger auto`.

### Sample sprites

- **Characters** (3×4 walk sheets): `player`, `elder`, `mom`, `fisher`, `villager`, `guard`, `merchant`.
- **Objects:** `chest`, `sign`, `gate`.
- **Faces** (`portrait <name> [happy]`): `elder`, `mom`, `fisher`, `merchant`, each with a `_happy` variant.
- **Item icons:** `sprites/items.png` has 4 icons: 0 key, 1 potion, 2 herb, 3 fish.

You can reuse a sheet for several NPCs. If you need new art, see §9.

---

## 6. Scripts

| Command | Effect |
|---|---|
| `say <text>` | Message box. `\n` forces a line break; `{var}` inserts a variable's value. Keep each line under ~180 characters and use several `say` lines for long speeches |
| `name <text>` / `name -` | Set or clear the speaker label |
| `portrait <face> [expr]` / `portrait -` | Face picture in the following messages |
| `notify <text>` | Corner popup; doesn't wait |
| `set <flag>` / `clear <flag>` | Global booleans |
| `var <v> = n` / `+= n` / `-= n` | Global integers (unset = 0). `gold` is shown on the item screen |
| `give <item> [n]` / `take <item> [n]` | Inventory |
| `if <cond>` / `ifnot <cond>` … `else` … `endif` | Branching (nestable) |
| `choice [cancel]` / `option <label>` … `endchoice` | Menu of up to 6 options; with `cancel`, Esc picks the last option |
| `warp <map> <x> <y> [dir]` | Change map; **ends the script** |
| `wait <sec>` | Pause |
| `move <target> <steps>` / `move_nowait …` / `waitmoves` | Move routes for `self`, `player` or an event name |
| `quest start\|stage\|done <id> [n] [quiet]` | Quest progress |
| `music <track> [fade]` / `music stop [fade]` | Music |
| `sound <name>` | Sound effect (sample: `chest`, `coin`, `door`, `blip`, `confirm`, `cursor`, `cancel`) |
| `stay` | Inside `onleave`: cancel the warp |

**Conditions**, used by `if`, `ifnot`, `hideif` and `showif`:

- `<flag>`
- `<var> <op> <n>` (operators `== != < <= > >=`)
- `has <item> [n]`
- `item <item> <op> <n>`
- `quest <id> started|done|>= n`
- `facing <event>` (in item `use` scripts only)
- `leaving <map>` (in `onleave` only)

There is no `and`/`or`; nest `if` blocks instead.

**Move steps:** `up down left right` (repeat with `*N`), `face <dir>`, `face player`, `toward_player`, `away_from_player`, `random`, `wait <sec>`.

**Map scripts** (top level of a map file):

```
onenter
  ...runs on every arrival...
end
onleave
  if leaving forest
    ifnot has lantern
      say It's too dark to go without a lantern.
      stay
    endif
  endif
end
```

### 6.1 Patterns

**A chest that only opens once:**

```
event Chest_1 7 3
  image chest
  ifnot opened_Chest_1
    sound chest
    give potion
    notify Got a Potion!
    set opened_Chest_1
  else
    say It's empty.
  endif
end
```

**A shop:**

```
event Shopkeeper 10 4
  sprite merchant
  say Welcome! You have {gold} gold.
  choice cancel
    option Potion (20 G)
      if gold >= 20
        var gold -= 20
        give potion
        sound coin
      else
        say You can't afford that.
      endif
    option Leave
      say Come again!
  endchoice
end
```

**An NPC whose lines change with the story:** branch on flags or quest progress. Put the newest state first.

```
  if quest find_key done
    say Thank you again!
  else
    if has old_key
      say You found it! Bring it to the gate.
    else
      say The key must be somewhere in the house.
    endif
  endif
```

**A blocker that disappears:** `hideif gate_open` on a solid `image gate` event. Set `gate_open` somewhere else.

**An item used on something:**

```
item old_key
  name Old Key
  desc Heavy and rusty.
  icon 0
  use
    if facing Gate
      take old_key
      set gate_open
      say The gate creaks open.
    else
      say There's nothing to unlock here.
    endif
  enduse
end
```

**A one-time intro cutscene:**

```
event Intro 0 0
  passable
  trigger auto
  hideif intro_done
  move Fisher down*2 face player
  name Fisher
  say Morning!
  move Fisher up*2
  set intro_done
end
```

---

## 7. Items, quests and status

**`data/items.txt`**

```
item potion
  name Potion
  desc Restores a little energy.
  icon 1
  use
    take potion
    say You feel refreshed!
  enduse
end
```

Items without a `use` block can't be used, but they still work for `has` and `take`. A `use` script only uses the item up if it runs `take`.

**`data/quests.txt`**

```
quest find_key
  title The Old Key
  main
  desc The south gate has been locked for years.
  stage Ask Mom about the key.
  stage Find the key.
  stage Open the south gate.
  done The gate is open!
end
```

Use `quest start find_key` at the hook, `quest stage find_key 2` as the player progresses, and `quest done find_key` at the end. A quest can have at most 16 stages. Progress is stored in the variable `quest_<id>`.

**`data/status.txt`** is optional. A meter is a view of a variable, for example relationships:

```
page relationships
  title Relationships
end
meter mia_affection
  label Mia
  page relationships
  max 100
  color 240 120 170
end
```

---

## 8. Audio

Refer to tracks and sounds by file name without the extension.

- **Sample music:** `village`, `home`, `title`.
- **Sample sound effects:** `blip`, `cursor`, `confirm`, `cancel`, `chest`, `door`, `coin`.

A map's `music` line plays on arrival and crossfades from the previous track. New files go in `audio/music/` or `audio/sfx/` (`.ogg`, `.mp3`, `.wav` or `.qoa`).

---

## 9. Art (only if the sample art isn't enough)

All art is PNG with transparency.

- **Character sheet:** 3 columns (step, stand, step) × 4 rows (down, left, right, up). Frames are 16×16; taller frames such as 16×24 also work.
- **Object image:** any small PNG, bottom-aligned on its tile.
- **Faces:** `sprites/faces/<name>.png` and `<name>_<expr>.png`, 48×48 or 96×96.
- **Item icons:** 16×16 cells in `sprites/items.png`, numbered left to right, top to bottom. You can widen the strip.
- **Tilesets:** a grid of 16×16 tiles plus a `.tileset` file (`tile <char> <index> [solid] [auto] [bridge] [anim <frames> <sec>] [vary <n>]`). Prefer the bundled `world` tileset. If you change it, edit `$LL/tools/tilegen.c`, run `$LL/build/assetgen` (it rewrites the sample's `assets/`), and copy the results over.

You can't draw PNGs by hand-typing. Generate them with a small script (Python with Pillow, or C with raylib like `tools/assetgen.c`), or reuse and recolor existing sheets.

A missing image shows a magenta checkerboard in-game, which makes it easy to spot in screenshots.

---

## 10. Verifying (do this after every map)

**1. Parse check.** Load each map and print only problems:

```sh
for m in "$GAME"/maps/*.map; do
  id=$(basename "$m" .map)
  "$LL/build/lanternloom" --project "$GAME" "$id" --shot /tmp/ll_$id.png --frames 30 2>&1 | grep -E "WARNING|ERROR" | sed "s/^/[$id] /"
done
```

You want no output. Warnings look like `WARNING: house:93: unknown event keyword 'sya'` (map, line, problem). Data files (items, quests, game.txt) are loaded on every run, so their warnings show up here too.

**2. Reference check.** The engine does *not* catch these when it loads a map, so check them yourself:

```sh
cd "$GAME"
# warps pointing at maps that don't exist
grep -hoE "^\s*warp [A-Za-z0-9_]+|^warp [0-9]+ [0-9]+ [A-Za-z0-9_]+" maps/*.map data/items.txt \
  | awk '{print $NF}' | sort -u | while read t; do [ -f "maps/$t.map" ] || echo "missing map: $t"; done
# sprites/images that don't exist
grep -hoE "^\s*(sprite|image) [A-Za-z0-9_]+" maps/*.map | awk '{print $2}' | sort -u \
  | while read s; do [ -f "sprites/$s.png" ] || echo "missing sprite: $s"; done
# items given/taken/tested but never defined
grep -hoE "^\s*(give|take) [a-z0-9_]+|(if|ifnot|hideif|showif) (has|item) [a-z0-9_]+" maps/*.map data/items.txt \
  | awk '{print $NF}' | sort -u \
  | while read i; do grep -q "^item $i\$" data/items.txt || echo "undefined item: $i"; done
# flags tested but never set
grep -hoE "(if|ifnot|hideif|showif) [a-z_][a-z0-9_]*$" maps/*.map data/items.txt | awk '{print $2}' | sort -u \
  | while read f; do grep -qE "set $f\b" maps/*.map data/items.txt || echo "flag never set: $f"; done
```

**3. Look at it.** Render a map at a chosen tile and open the PNG (320×240; scale it up to inspect):

```sh
"$LL/build/lanternloom" --project "$GAME" village --at 10 8 --shot /tmp/v.png --frames 90
```

Check that:

- nothing is black where the player should walk,
- roofs sit on top of walls,
- tall objects line up (top directly above bottom),
- there are no magenta checkerboards,
- NPCs aren't standing inside solid tiles.

Auto events run during the shot, so a message box may be covering the bottom of the screen; use more `--frames` or a different `--at` to see past it. `--at` places the player even on a solid tile, so a screenshot doesn't prove a tile is reachable.

**4. Reachability.** Make sure every warp landing tile and every NPC you must talk to can be reached on foot: there must be a path of walkable ground with no solid decor and no solid events in the way.

**5. Optional: open it in the editor** (`$LL/build/lanternloom-editor "$GAME"`). Its script validator underlines unknown commands, warps to missing maps and unknown items.

---

## 11. Export (optional)

```sh
"$LL/build/lanternloom-editor" "$GAME" --export all --archive --out "$GAME/exports"
```

This needs runtimes, which you build once with `$LL/tools/build-runtimes.sh`. The output is a macOS `.app`, a Windows `.exe` and Linux binaries, each with a packed `game.pak`.

---

## 12. Common mistakes

- **Ragged rows** (layers with different widths or heights). This shifts everything. Generate the rows with code and check their lengths.
- **A warp landing on another warp or door tile**, which bounces the player straight back. Land one tile in front.
- **`trigger auto` without a `hideif` guard and a `set`**, which loops on every entry.
- **A flag name typo** (`gate_opened` vs `gate_open`). Run the reference check.
- **Holes in the ground layer.** Empty ground is black void.
- **A solid object on a tile the story needs you to walk through.**
- **More than 64 commands in one event**, which truncates the script with a warning.
- **Using `and`/`or` in conditions**, which don't exist. Nest `if`s instead.
- **Code after `warp` in the same script**, which never runs.
- **Comments outside events.** They're fine in hand-written files, but saving the map from the editor drops them. Put notes inside events or in a separate design doc.
- **Editing `saves/`**, or expecting NPC positions to persist (they reset on map entry).
