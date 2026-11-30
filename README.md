# Lanternloom

A small tile-based adventure/RPG engine in C11 + raylib, along the lines of RPG Maker.

## Build & run

```sh
cmake -S . -B build
cmake --build build
./build/lanternloom-editor        # the editor: create / open projects and edit everything
./build/lanternloom               # play the bundled sample (assets/) from its title screen
./build/lanternloom --project ~/AdventureProjects/MyQuest   # play any project
./build/lanternloom house         # skip the title: new game on a map (add --at X Y to pick the tile)
./build/lanternloom --shot out.png [--frames N]   # render N frames (default 60), save a PNG, exit (testing)
./build/assetgen                  # regenerate the placeholder PNGs in assets/
```

Game controls: arrows/WASD move · Z/Space/Enter talk/advance/select/use · Shift or X run (X also fast-forwards text) · I/Tab/C item screen · Esc pause menu (Items / Save / Load / Title / Quit) · X/Esc back/cancel · F11 fullscreen.

## Projects

A game is a folder. `assets/` is the bundled sample project (Greenvale); new projects look the same:

```
MyQuest/
  data/game.txt        title, subtitle, start map, title-screen map
  data/items.txt       item definitions (with use scripts)
  maps/*.map           maps: layers, events, scripts
  tilesets/*.tileset   tile characters -> image tiles (+ the PNGs)
  sprites/*.png        character sheets, object images, items.png icons
  audio/music/*        looping tracks (.ogg .mp3 .wav .qoa)
  audio/sfx/*          sound effects
  saves/slotN.sav      written by the game
```

Everything is plain text, so projects diff and merge nicely in git. Having an AI agent write a game? Give it [`docs/AGENT_GUIDE.md`](docs/AGENT_GUIDE.md), for example copied into the project as `CLAUDE.md` or `AGENTS.md`.

## The editor

`./build/lanternloom-editor [project-folder]`. On launch: **New Project** (empty starter, or a copy of the sample game), **Open Project**, the bundled sample, or a recent project. You can also drag a project folder onto the window.

| Tab | What you can do |
|---|---|
| **Maps** | Create, delete, **rename** and resize maps; set title, tileset and start position; edit the map's **On enter** / **On leave** scripts. Paint the Ground / Decor / Overhead layers with Pencil, Rect, Fill, Erase and Pick; show/hide and dim layers; zoom and pan. Place, drag and edit events. |
| **Event editor** | Double-click an event (or empty ground) in Events mode. Set name, position, sprite (with animated preview), facing, trigger, passable, movement (wander / route / speed) and hide/show conditions. The script editor has syntax highlighting, line numbers, undo, auto-indent, an Insert-command menu, and **live validation**: the engine's own parser checks every line, plus warps to missing maps and unknown items. |
| **Tilesets** | Create a tileset from any PNG in `tilesets/`; click tiles to give them map characters; set solid, autotile, bridge, animation frames/speed and variants; see where characters are used. |
| **Items** | Create and delete items; edit ID, name and description; pick an icon; write the `use` script (same validated script editor). |
| **Sprites** | Browse sprites with a walk-cycle preview for character sheets; see which events use each one; import PNGs (path field or drag & drop). |
| **Audio** | Music tracks and sound effects: preview, import (path or drag & drop), and where each is used. |
| **Status** | Status pages (e.g. Relationships, Farm) and the meters on them: label, range, colour, face, bar or number, HUD, show conditions; reorder and move meters between pages; live preview. |
| **Quests** | Quests for the journal: title, main/side, description, ordered stages, completion text; copyable script lines; which events use each quest. |
| **Game** | Title, subtitle, start map, title-screen map. |

**Play** (F5) saves and runs the whole game; **Test** (F6) on the Maps tab runs the current map from its start position. The editor runs `lanternloom` from the same folder.

Editor shortcuts:

| Keys | Action |
|---|---|
| Cmd/Ctrl+S | Save all |
| Cmd/Ctrl+Z, Cmd/Ctrl+Shift+Z | Undo / redo (map edits; inside a script editor, text edits) |
| P R F E I V T | Pencil, Rect, Fill, Erase, Pick, Events, Start tools |
| 1 2 3 | Ground / Decor / Overhead layer |
| G | Toggle grid |
| Right-click (map) | Menu: new event / NPC / sign / chest / door-warp / auto-run here, paste, set start, test play from here; on an event: edit, copy, cut, duplicate, delete |
| Alt/Option+click | Pick the tile under the cursor (paint tools) |
| Wheel / middle-drag or Space+drag | Zoom / pan |
| Delete, Enter (Events tool) | Delete / edit the selected event |
| Cmd/Ctrl+C, X, V, D (Events tool) | Copy, cut, paste, duplicate events (paste works in any tool) |
| F5 / F6 | Play game / test current map |

Notes:
- **Adding events:** right-click any tile on the map and choose what to create: a blank event, a door/warp, an auto-run event, or one of **this project's templates**. They open straight in the event editor (Cancel removes them again).
- **Event templates** (`data/templates.txt`) are ordinary event blocks that become **New \<name\>...** entries in that menu, so each game offers its own things (a shopkeeper, a crop plot, a save crystal...). To make one, right-click an event you've set up and choose **Save as template...**. **Manage templates...** edits (in the full event editor), renames, deletes or places them. Editing a template affects new copies only, not ones already on maps. `$NAME` in a template's script becomes each copy's name (e.g. `ifnot opened_$NAME`), and saving an event turns flags like `opened_Chest_2` back into `opened_$NAME` automatically. A template whose sprite isn't in the project shows greyed out with what's missing. New projects start with NPC / Sign / Chest templates that match the art they include; the sample has Villager / Sign / Chest. With the Events tool, clicking an empty tile selects it (yellow outline) and **New** puts the event there.
- **Warps without remembering coordinates:** **New door / warp...** (right-click menu) and **Pick warp destination...** (event editor) open a picker. Choose the target map, click where the player should arrive, and set the facing. It warns if that tile is solid or occupied.
- **Map tree:** organise maps under other maps, e.g. rooms inside a house inside a village. Drag a map onto another in the Maps list to nest it, or onto the empty space below to make it top level. You can also use **Inside** in Map properties. **New...** puts the new map under the selected one (changeable in the dialog). Arrows expand and collapse branches. Renaming a map keeps its children attached; deleting one moves its children up a level. The tree is stored as a `parent <map>` line in each map file. It only organises maps and doesn't affect the game.
- **Renaming maps** (Map properties, then **Rename...**) also updates every `warp <map>` and `if leaving <map>` in event, map and item scripts, plus the game's start and title-screen map. The dialog previews what will change. Files are renamed when you save, and save files made on that map are updated too. Map IDs must be unique ignoring case, because macOS and Windows disks treat `Cave.map` and `cave.map` as the same file.
- **Copy / paste events:** a copied event goes on the system clipboard as map-file text (`event Name x y ... end`). It pastes into another map, another project, or a text editor, and `event` / `warp` blocks copied from a `.map` file paste into the editor. Pastes land under the mouse (or beside the selected event), move to the nearest free tile if that one's taken, keep several events' layout, and get unique names (`Guard` becomes `Guard_2`).
- Unsaved changes are marked with `*`; closing or switching projects asks before discarding them.
- Map files are rewritten in a canonical form when saved. Scripts keep your formatting and `#` comments, but comments *outside* events (in the map header or between blocks) are dropped.
- Undo covers map painting, resizing, and event placement/edits; property text fields (like the map title) aren't undoable.

## Exporting a game

**Export** in the top bar (Cmd+E, or **Export Game...** on the Game tab) builds a standalone copy of the project that players can run without Lanternloom:

| Platform | Output | Notes |
|---|---|---|
| macOS (Apple Silicon + Intel) | `<Name>-macos/<Name>.app` (data in `Contents/Resources/game.pak`) | One universal app, macOS 11+. Ad-hoc signed. Without an Apple Developer ID / notarization, players open it the first time with right-click → Open. |
| Windows (64-bit) | `<Name>-windows/<Name>.exe` + `game.pak` | No DLLs or installer needed. |
| Linux x86-64 / ARM64 | `<Name>-linux-x64/<Name>` + `game.pak` | Needs glibc 2.35+ (Ubuntu 22.04+, Debian 12+, Fedora 36+, current SteamOS) and X11 or XWayland. |

`<Name>` is the game's title made safe for file names. Output goes to `<project>/exports/` unless you change it. **Also make archives** adds `.zip` files (`.tar.gz` for Linux, which keeps the executable bit) ready to upload, e.g. to itch.io.

What's included: `maps/`, `tilesets/`, `sprites/`, `data/` and `audio/`. Not included: the project's `saves/`, `data/templates.txt` (editor only), hidden files and anything else in the folder.

**Pack game data** (on by default) puts all of that into one `game.pak`. Each file is compressed when that makes it smaller, then scrambled with a key built into Lanternloom plus a random salt per pack. Players can't browse or read the maps, scripts, art or music as files, and the download gets smaller (the sample: 609 KB → 456 KB). This stops casual peeking, not a determined data-miner: the key ships inside the game, as with any game. Untick it, or pass `--loose`, to ship plain files in a `game/` folder instead (handy for modding or debugging). The engine uses `game.pak` if present and falls back to `game/`. File names inside the pack are matched ignoring case, like on macOS and Windows disks.

In an exported game, saves and options go to the player's own folder, named after the **Game ID** (Game tab; defaults to the title):
macOS `~/Library/Application Support/<id>/`, Windows `%APPDATA%\<id>\`, Linux `~/.local/share/<id>/`.
Set a Game ID before releasing, so renaming the game later doesn't lose players' saves. Playtesting from the editor still uses the project's `saves/` folder.

**Icon** (Game tab) picks a sprite to use as the app icon. It's scaled up with crisp pixels, so square images look best. macOS gets an `.icns` in the bundle; Windows and Linux show it as the window icon. The `.exe` file itself has the default icon.

### Runtimes

Exporting copies a prebuilt engine for each platform (a *runtime*) from `runtimes/<platform>/` next to the editor. A runtime is the engine built against a static raylib, so it runs without Homebrew or DLLs. Build them once, and again after changing engine code:

```sh
tools/build-runtimes.sh            # all: macos windows linux
tools/build-runtimes.sh macos      # just one
```

`macos` needs Xcode's command line tools. `windows` and `linux` build inside a container (podman or docker) from `tools/runtimes/Containerfile`. The container is created the first time, which takes a few minutes. Results go to `build/runtimes/`, and platforms without a runtime are greyed out in the Export dialog.

From a script or CI, without opening a window:

```sh
./build/lanternloom-editor path/to/project --export all --archive [--out DIR]
```

`--export` takes `all` or a comma list of `macos`, `windows`, `linux`, `linux-x64` and `linux-arm64`. Add `--loose` for plain files instead of `game.pak`. The exit status is non-zero if any platform failed.

## Releasing Lanternloom

A release package holds the editor, the engine, export runtimes for **every** platform (so any download can export games for macOS, Windows and Linux), the Greenvale sample and the docs:

| Package | Contents |
|---|---|
| `Lanternloom-<ver>-macos.zip` | `Lanternloom.app` (universal, macOS 11+, ad-hoc signed), README, docs |
| `Lanternloom-<ver>-windows-x64.zip` | `lanternloom-editor.exe`, `lanternloom.exe`, `runtimes/`, `sample/`, docs |
| `Lanternloom-<ver>-linux-x64.tar.gz`, `-linux-arm64.tar.gz` | same layout as Windows (glibc 2.35+, X11/XWayland) |

When the editor finds a `sample/` folder next to itself (or in the app bundle's `Resources/`), it acts as an installed copy. **Open the bundled sample** copies Greenvale to `~/AdventureProjects/Greenvale` first, so the install folder is never written to. The recent-projects list goes in the user's app-data folder.

**GitHub Actions** (`.github/workflows/release.yml`):
- Pushing a tag `vX.Y.Z` builds every package and publishes a GitHub Release with the packages and `SHA256SUMS` attached. A tag with a `-`, like `v0.2.0-beta.1`, becomes a pre-release.
- **Run workflow** (Actions > Release) builds the packages without releasing and keeps them as a workflow artifact.
- The macOS runner builds the universal runtime and editor. The Linux runner builds Windows and Linux in the same container as `tools/build-runtimes.sh`. A macOS job then packages, signs, smoke-tests an export and publishes.

**Locally** (on a Mac with podman or docker):

```sh
tools/build-runtimes.sh all          # export runtimes -> build/runtimes/
tools/dist.sh build all              # editor + engine per platform -> build/dist-bin/
tools/dist.sh package 0.2.0 all      # -> dist/Lanternloom-0.2.0-*.zip|tar.gz + SHA256SUMS
```

## Code layout

```
core/      shared by the game and the editor (built as lanternloom_core)
engine/    the game runtime: lanternloom
editor/    the editor: lanternloom-editor
tools/     assetgen: placeholder art and audio
assets/    the sample project (Greenvale)
```

`engine/` and `editor/` both build on `core/`; `core/` depends on neither. Each target only has its own folder (plus `core/`) on its include path, so the editor can't accidentally use game-only code.

| Path | Purpose |
|---|---|
| `core/core.c`, `core.h` | Project root and save folder paths, screen/tile constants, direction helpers |
| `core/util.c` | String and line helpers |
| `core/mapformat.h` | Map layers and size limits |
| `core/script.h`, `core/scriptparse.c` | Script data types and the command parser (also used by the editor's validator) |
| `core/state.c` | Flags, number variables, inventory, `if` conditions |
| `core/actor.c` | Tile-to-tile movement and route parsing |
| `core/tileset.c` | Tileset load/save and tile drawing |
| `core/assets.c` | Texture cache; missing files show a magenta checkerboard |
| `core/config.c` | `data/game.txt` load/save |
| `core/pack.c` | `game.pak`: writer (export) and reader (hooks raylib's file loading) |
| `core/status.c`, `core/quests.c` | `data/status.txt` and `data/quests.txt` load/save |
| `engine/main.c` | Window, 320×240 virtual screen, pixel-perfect scaling, command line |
| `engine/game.c` | Game state, modes (title / playing), input, triggers, camera, drawing, fades |
| `engine/map.c` | Map file loader, layer drawing, collision |
| `engine/script.c` | Event script interpreter |
| `engine/movement.c` | Collision, move routes, NPC wandering/patrols |
| `engine/dialogue.c`, `engine/menu.c`, `engine/ui.c` | Message box; choice, item, pause, status, journal, options and title screens; UI helpers |
| `engine/items.c` | Item database incl. `use` scripts |
| `engine/save.c` | Save slots |
| `engine/audio.c` | Music (crossfades) and sound effects |
| `engine/draw.c` | Character sheet / object sprite drawing |
| `editor/edmain.c` | Editor window, top bar, shortcuts, playtest, drag & drop |
| `editor/eui.c` | Immediate-mode UI toolkit (buttons, fields, dropdowns, lists, menus) |
| `editor/textedit.c` | Multi-line script editor widget |
| `editor/edmap.c`, `editor/edproject.c` | Editor data model: maps (with undo), projects, items, templates |
| `editor/panel_*.c` | The editor's tabs |
| `editor/eddialogs.c` | Event editor and other dialogs |
| `editor/edvalidate.c` | Script validation |
| `editor/export.c` | Desktop export (dialog, `.app` bundles, archives, `--export`) |
| `tools/build-runtimes.sh`, `tools/runtimes/` | Builds the export runtimes (static raylib; container for Windows/Linux) |
| `tools/dist.sh`, `.github/workflows/release.yml` | Release packages of the editor for every platform; CI that builds and publishes them |
| `tools/assetgen.c` | Generates the placeholder sprites, faces, music and sounds |
| `tools/tilegen.c` | Generates the `world` tileset image and its `.tileset` file |

## Art

**Portraits** (`sprites/faces/<character>.png`, plus `<character>_<expression>.png` for moods): any size, scaled to a 48×48 frame on the left of the message box. 48×48 or 96×96 art looks crispest. `portrait mia happy` uses `mia_happy.png` and falls back to `mia.png` if that expression doesn't exist. A portrait stays up for every following `say` until `portrait -` or the end of the script. The editor's Sprites tab has a **Faces** view with a preview inside a message box.

All art is plain PNG; overwrite the generated files with your own (keep the layouts below), or add new ones.

**Tilesets**: a grid of square tiles (16 px by default; other sizes are scaled to 16). Use transparency for decor/overhead tiles.

**Character sheets** (`sprite <name>` → `assets/sprites/<name>.png`): 3 columns × 4 rows.
Columns are walk frames (step, stand, step); rows are facing down, left, right, up — the RPG Maker layout.
Frames can be bigger than a tile (e.g. 16×24); they're centered and stand on the bottom of the tile.

**Objects** (`image <name>`): any single image, bottom-aligned on its tile.

## Tileset format (`tilesets/<name>.tileset`)

```
image world.png                 # relative to assets/tilesets/ (default <name>.png)
tilesize 16
tile . 0 vary 2                 # char, tile index, options...
tile ~ 0 solid auto anim 4 0.3
```

Tile indexes count left-to-right, top-to-bottom. Options:

| Option | Meaning |
|---|---|
| `solid` | Blocks movement |
| `anim <frames> <seconds>` | Cycles through `index … index+frames-1` |
| `vary <n>` | Picks one of `index … index+n-1` per position, to break up repetition |
| `auto` | Autotile: `index` is the top-left of a 2×3 block and edges/corners join up with neighboring cells of the same character (see below) |
| `bridge` | Walkable even when a tile on a layer below it is solid (a bridge on the decor layer over water) |

**Autotiles.** Paint an area with one character and its borders draw themselves. The block is 2 tiles wide and 3 tall, as in RPG Maker:

```
[single tile ] [inner corners]
[ 2x2 area: outer corners, edges, center ]
```

Each cell is put together from four 8×8 quarters chosen by its neighbors, so 6 tiles cover every shape, inside corners included. The map edge counts as a matching neighbor. For an animated autotile, frame *f*'s block sits 2·*f* tiles to the right.

`-` and space are reserved for "no tile". Text after `#` is a comment.

## Map format (`maps/<id>.map`)

```
title Greenvale Village        # name shown on entry
parent world_map               # optional: where this map sits in the editor's map tree
tileset world                  # default: world
start 8 8 down                 # player start when the game begins on this map

layer ground                   # one character per tile, until `end`
.....
.===.
end

layer decor
T---T
-,---
end

layer overhead
-O---
end

warp 2 1 house 4 6 up          # touch tile (2,1) -> map "house" at (4,6), facing up

event Elder 3 1                # name (underscores show as spaces), x, y
  sprite elder
  face left
  say Hello there!
end
```

Lines starting with `#` are comments (outside layer blocks).

### Map scripts

```
onenter                        # every time the player arrives on this map
  var visits += 1
end

onleave                        # just before a warp takes the player off this map
  if leaving village
    ifnot got_key
      say You can't leave without the key!
      stay                     # cancel the trip
    endif
  endif
end
```

- **onenter** runs on every arrival: walking in through a warp, New Game, or loading a save made here. Then every auto event (`trigger auto`) on the map runs, one after another in map order. Auto events are checked when their turn comes, so `onenter` can hide one by setting a flag.
- **onleave** runs when a `warp` would take the player away, while the map is still on screen. `if leaving <map>` checks the destination, `stay` cancels the trip, and a `warp` inside onleave sends the player somewhere else instead. Loading a save or returning to the title doesn't count as leaving.
- In the editor: Maps tab, **Map scripts**, then **On enter...** / **On leave...**.

### Layers

| Layer | Drawn | Notes |
|---|---|---|
| `ground` | first | An empty ground tile is impassable void (drawn black) |
| `decor` | below characters | Furniture, fences, trunks, flowers |
| `overhead` | above characters | Tree canopies, roof eaves, arches: things you walk *behind* |

A tile is blocked if a tile on **any** layer is `solid`. Layers can have different heights and widths; missing cells are empty.
`tiles` is accepted as an alias for `layer ground`.

### Tiles in the `world` tileset

`tools/tilegen.c` generates both `world.png` and `world.tileset`; this is the full list. ✓ = solid.

**Terrain autotiles:** paint areas of these and the edges join up by themselves.

| Char | Tile | | Char | Tile | | Char | Tile |
|---|---|---|---|---|---|---|---|
| `~` | water with banks (animated) ✓ | | `R` | red roof ✓ | | `"` | tall grass (decor) |
| `=` | dirt path | | `Q` | slate roof ✓ | | `^` | rocky cliff (decor) ✓ |
| `s` | sand | | `r` | rug (decor) | | `%` | tilled soil |
| `:` | bare earth | | `h` | hedge (decor) ✓ | | `c` | cobblestone |

**Ground and buildings**

| Char | Tile | | Char | Tile | | Char | Tile |
|---|---|---|---|---|---|---|---|
| `.` | grass (4 variants) | | `#` | stone wall ✓ | | `n` | log wall ✓ |
| `f` | wood floor | | `w` | stone wall + window ✓ | | `W` | log wall + window ✓ |
| `_` | stone floor | | `D` | door in stone wall | | `d` | door in log wall |
| `S` | stone stairs | | `I` | interior wall ✓ | | | |

**Decor**

| Char | Tile | | Char | Tile | | Char | Tile |
|---|---|---|---|---|---|---|---|
| `,` | flowers | | `F` / `E` | fence, horizontal / vertical ✓ | | `j` | clay jar ✓ |
| `'` | grass tufts | | `G` | gravestone ✓ | | `M` | hay bale ✓ |
| `o` | rock ✓ | | `*` | wheat | | `&` | firewood ✓ |
| `b` | berry bush ✓ | | `u` | well ✓ | | `v` | lily pad (over water) |
| `k` | stump ✓ | | `K` | barrel ✓ | | `m` | mushrooms |
| `T` | small tree ✓ | | `x` | crate ✓ | | `+` / `\|` | bridge, east-west / north-south |

**Two tiles tall:** put the bottom on the decor layer and the top on the overhead layer directly above it, so characters walk behind the top.

| Bottom (decor) | Top (overhead) | |
|---|---|---|
| `Y` ✓ | `O` | tall tree |
| `P` ✓ | `A` | pine |
| `L` ✓ | `l` | lamp post |

**Furniture (decor):** `X` table, `C` chair, `B` bookshelf, `p` potted plant, `Z`/`z` bed (head above foot), `V` fireplace (animated), `U` dresser, `H` counter, `q` cauldron. All solid.

### Event properties

| Property | Meaning |
|---|---|
| `sprite <name>` | Character sheet; the event turns to face you and speaks under its name |
| `image <name>` | Static image (chest, sign, …) |
| *(neither)* | Invisible |
| `face down\|left\|right\|up` | Starting direction |
| `trigger action\|touch\|auto` | Activated by talking (default), by stepping on or bumping into it, or on entering the map |
| `passable` | Player can walk through it (and it walks through other characters) |
| `wander [radius]` | Walks around randomly, staying within `radius` tiles of its start (0/omitted = anywhere) |
| `route <steps>` | Repeats a move route forever (see below), e.g. a guard's patrol |
| `speed <tiles/sec>` | Movement speed (default 3; the player walks at 4, runs at 7) |
| `hideif <condition>` | The event doesn't exist while the condition holds |
| `showif <condition>` | The event doesn't exist until the condition holds |

### Script commands

| Command | Effect |
|---|---|
| `portrait <character> [expression]` | Show `sprites/faces/<character>_<expression>.png` (or `<character>.png`) in following messages; `portrait -` hides it |
| `notify <text>` | Popup at the top-right that fades after ~3 s; `{var}` works; the script doesn't wait |
| `say <text>` | Show a message. `\n` forces a line break; long text wraps and pages automatically. `{var}` inserts a variable's value |
| `name <text>` / `name -` | Set or clear the speaker label (defaults to the event name for characters) |
| `set <flag>` / `clear <flag>` | Global on/off switches, shared across maps |
| `var <name> = <n>` / `+= <n>` / `-= <n>` | Global integer variables (unset = 0) |
| `give <item> [n]` / `take <item> [n]` | Add/remove items (default 1). `take` never goes below 0 |
| `if <condition>` / `ifnot <condition>` … `else` … `endif` | Conditionals (can be nested) |
| `choice [cancel]` … `option <label>` … `endchoice` | Menu; see below |
| `warp <map> <x> <y> [dir]` | Move to another map. Ends the script |
| `wait <seconds>` | Pause |
| `move <target> <steps>` | Run a move route and wait for it to finish. Target: `self`, `player`, or an event name |
| `move_nowait <target> <steps>` | Same, but the script continues immediately (several characters can move at once) |
| `waitmoves` | Wait until every running `move` / `move_nowait` has finished |
| `stay` | In an `onleave` script: cancel the warp that's taking the player away |
| `quest start\|stage\|done <id> [n] [quiet]` | Quest progress (see Quests) |
| `music <track> [fade]` / `music stop [fade]` | Change or stop the music (see Sound & music) |
| `sound <name>` | Play a sound effect |

### Conditions

Used by `if`, `ifnot`, `hideif` and `showif`.

| Form | True when |
|---|---|
| `<flag>` | the flag is set |
| `<var> <op> <n>` | e.g. `gold >= 20`. Operators: `==` `!=` `<` `<=` `>` `>=` |
| `has <item> [n]` | the player holds at least `n` (default 1) |
| `item <item> <op> <n>` | e.g. `item potion == 0` |
| `facing <event>` | the player is standing in front of that event, facing it (not usable in `hideif`/`showif`) |
| `leaving <map>` | an `onleave` script is running for a warp to that map |

### Choices

```
say Welcome! You have {gold} gold.
choice cancel
  option Potion (20 G)
    if gold >= 20
      var gold -= 20
      give potion
    else
      say You can't afford that.
    endif
  option Nothing
    say Come again!
endchoice
```

- Up to 6 options. Each option's commands run until the next `option` or `endchoice`; then the script continues after `endchoice`.
- A `say` right before a `choice` stays on screen while the player picks.
- `choice cancel` lets X/Esc pick the **last** option; without it, the player has to choose.
- Option labels can use `{var}` too.

## Items (`data/items.txt`)

```
item potion            # id used by give/take/has
  name Potion
  desc A small bottle of something red.
  icon 1               # index into assets/sprites/items.png (16x16 icons)
  use                  # optional: runs when the player uses it
    take potion        # items are only used up if the script takes them
    say You feel refreshed!
  enduse
end

item old_key
  ...
  use
    if facing Gate     # react to what the player is standing in front of
      take old_key
      set gate_open
    else
      say There's nothing to unlock here.
    endif
  enduse
end
```

The item screen (I/Tab/C, or Items in the pause menu) lists everything held, with icons, counts, the selected item's description, and the `gold` variable in the corner. The world pauses while it's open. Z uses the selected item: the screen closes and its `use` script runs in the field. Items without a `use` block show "You can't use that here." `use` scripts can use every script command; `move self` does nothing there because an item has no body to move.

Giving an item that isn't defined still works (it shows by id) but logs a warning.

## Title screen (`data/game.txt`)

```
title Greenvale                 # big title text, also the window title
subtitle A very small adventure
id Greenvale                    # optional: exported games' save folder name (default: title)
icon chest                      # optional: sprites/<icon>.png as the app/window icon
start village                   # where New Game begins (at that map's `start`)
titlemap village                # optional: map that slowly scrolls behind the title (default: start)
```

The title shows **Continue** (loads the most recently written save), **New Game**, **Load** (slot picker) and **Quit**. Continue and Load are greyed out until a save exists.
The background map's NPCs wander and patrol as usual. Auto events don't run there, so intro cutscenes wait for New Game.
**Title** in the pause menu returns here; progress since the last save is lost (no confirmation yet).

## Status pages & meters (`data/status.txt`)

```
page relationships
  title Relationships
end

page farm
  title Farm Status
  showif has_farm          # optional: the page appears once this is true
end

meter mia_affection        # shows the variable mia_affection
  label Mia
  page relationships
  max 100                  # optional: min (default 0), max (default 100)
  color 240 120 170
  face mia                 # optional: sprites/faces/mia.png thumbnail
  showif met_mia           # optional
end

meter crops
  label Crops ready
  page farm
  style number             # value only, no bar
  hud                      # also show it in the top-left corner while playing
end
```

- Players open **Pause > Status** and switch pages with left/right. Hidden pages are skipped; if no page is visible, Status says "Nothing to show yet."
- A meter is just a view of a number variable: change it with `var mia_affection += 10`, branch on it with `if mia_affection >= 50`, and announce it with `notify Mia liked that! +10`.
- Meters keep the order they have in the file. A meter with no page shows nowhere except the HUD (if marked `hud`).
- Renaming a meter's variable in the editor doesn't rewrite scripts that use the old name.

## Quests (`data/quests.txt`)

```
quest find_key
  title The Old Key
  main                       # main quest (otherwise side)
  desc The south gate has been locked for years.
  stage Ask Mom about the old key.
  stage Find the key in the chest at home.
  stage Open the south gate.
  done The gate is open!     # shown in the journal's Completed tab
end
```

| Script | Effect |
|---|---|
| `quest start <id>` | Starts the quest at stage 1, with a "New quest" popup |
| `quest stage <id> <n>` | Moves to stage n, with a "Quest updated" popup |
| `quest done <id>` | Completes it, with a "Quest complete" popup |
| `... quiet` | Add to any of the above to skip the popup |
| `if quest <id> started` / `done` / `>= <n>` | Conditions (also work in hideif/showif) |

- Popups only appear when progress actually changes, so talking to someone twice doesn't repeat them. `quest start` on a quest that's already started does nothing.
- Progress is the variable `quest_<id>` (0 = not started, 1..N = stage, 1000 = done), so save files keep it automatically.
- Players open **Pause > Journal**: Active and Completed tabs (left/right), main quests first and marked `!`. The details show the description, the current objective, the steps done so far, and the completion text.
- The editor flags unknown quest IDs and stage numbers outside a quest's range. Changing a quest's ID doesn't rewrite scripts that use the old one, but they'll show up as problems.

## Sound & music

Files go in `audio/music/` (looping tracks) and `audio/sfx/` (effects); refer to them by file name without the extension. `.ogg`, `.mp3`, `.wav` and `.qoa` work.

| Where | What |
|---|---|
| map file: `music village` | Plays on arrival, crossfading from the previous track. If it's already playing (e.g. walking between village maps) it isn't restarted. `music none` = silence; no line = keep the current track. Editor: Map properties > Music. |
| script: `music <track> [fade]` | Switch tracks (fade in seconds, default 1) |
| script: `music stop [fade]` | Fade to silence |
| script: `sound <name>` | Play an effect (door, chest, coin...) |
| `game.txt`: `titlemusic`, `sound_text`, `sound_cursor`, `sound_confirm`, `sound_cancel` | Title-screen track; typing blip; menu sounds. Editor: Game tab. |

Players set **Music** and **Sound** volume in **Pause > Options**, saved in the project's `saves/options.txt`. `./build/assetgen` makes the sample's placeholder chiptunes and effects; new empty projects get the interface sounds. The editor flags `music`/`sound` lines whose files don't exist. If there's no audio device, the game runs silently.

## Saving

Esc opens the pause menu: **Items**, **Status**, **Journal**, **Options**, **Save**, **Load**, **Title**, **Quit**. There are 3 slots, each showing the map name and play time.

Saves are plain text in the project's `saves/slot1.sav`… (in an exported game, in the player's own folder; see [Exporting a game](#exporting-a-game)):

```
advsave 1
title Greenvale Village
map village
pos 6 9 left
time 3725.0
flag gate_open
var gold 77
item potion 2
```

What's saved: current map, player position and facing, play time, all set flags, all variables, and the inventory.
What isn't: NPC positions and anything mid-script. Events return to their starting spots on load, just like when you re-enter a map.
Saving goes through a temporary file, so a crash mid-save can't damage the existing slot. A damaged or unreadable file is rejected with a message and leaves the current game untouched.

### Move routes

Steps are separated by spaces; any step can be repeated with `*N`.

| Step | Effect |
|---|---|
| `up` `down` `left` `right` | Walk one tile (`left*3` = three tiles) |
| `face <dir>` / `face player` | Turn without moving |
| `toward_player` / `away_from_player` | One step toward / away from the player |
| `random` | One step in a random direction |
| `wait <seconds>` | Pause |

```
event Guard 17 15
  sprite guard
  route right*4 wait 1 left*4 wait 1      # patrol forever
end

event Intro 0 0
  trigger auto
  hideif intro_done
  move Fisher down*3 left*3 face player    # cutscene: walk over, wait until arrived
  move_nowait player face right
  say ...
  set intro_done
end
```

Behaviour:
- An NPC's own movement (`wander`/`route`) pauses while any script or message is running, so NPCs hold still while you talk to them. Movement started with `move` keeps going.
- Characters block each other. A `move` step blocked for more than 1 s is skipped, so cutscenes can't get stuck. A `route` waits until the way is clear.
- Steps taken by the player during a `move` don't set off touch events.
