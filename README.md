# Bounce Classic (Nokia) — OpenGL Course Project

A C++ / OpenGL / GLUT implementation of the classic Nokia **Bounce** game, built for **Code::Blocks** using a clean single-file `main.cpp` and editable `levels/` text files (no `.h` header files).

---

## 1. Project Structure
| File / Folder | Purpose |
|---|---|
| `main.cpp` | Complete C++ OpenGL/GLUT source code organized into 6 clear sections |
| `levels/` | Editable stage files (`level1.txt`, `level2.txt`, `level3.txt`; auto-detects up to `level9.txt`) |
| `BounceClassic.cbp` | Code::Blocks project file (open and press **Build & Run / F9**) |
| `README.md` | Project documentation, controls, course requirements map, and level/theme guide |

---

## 2. Controls & Shortcuts
| Input | Action |
|---|---|
| `Left / Right` Arrows (or `A / D` in EN) | Move the ball left / right |
| `Up` Arrow or `Space` (or `W` in EN) | Jump / Bounce (or float upward in water) |
| `Down` Arrow (or `S` in EN) | Dive strongly in water / Fast-fall in air |
| `P` | Pause / Resume game |
| `R` | Restart current stage (or restart from Stage 1 on Game Over / Victory) |
| `1` – `9` | Jump directly to Stage `1` – `9` |
| `F1` | Toggle the on-screen Controls & Rules panel |
| `F11` | Toggle Fullscreen mode |
| `+` / `-` | Zoom In / Zoom Out |
| `Esc` | Exit the game |
| **Mouse Left-Click (HUD)** | Click `PLAY/PAUSE`, `RESET`, `S1..SN`, or `RULES` buttons |
| **Mouse Left-Click (Playfield)** | Place a temporary 5-second Spring Pad (`Right-Click` to remove) |

---

## 3. Level Symbols & Game Objects Table
Each `.txt` file in `levels/` is a 2D character grid where each character represents one `36x36` tile:

| Symbol | Object / Visual | Behavior & Rules |
|---|---|---|
| `#` | Red/Themed Brick | Solid wall, floor, ceiling, or platform |
| `.` | Empty Space | Open air where the ball can move and jump |
| `S` | Start Point | Initial spawn position of the Red Ball |
| `O` | Golden Ring | Collectible hoop (`+100` pts). Collect **all** rings to unlock the `EXIT` gate |
| `E` | `EXIT` Gate | Locked with red Bresenham bars until all rings are collected; turns green when open |
| `^` | Floor Spikes | Placed on top of `#` bricks; touching them costs 1 Heart life |
| `v` | Ceiling Spikes | Placed directly underneath `#` bricks; touching them costs 1 Heart life |
| `B` | Bounce Pad | Yellow spring pad that launches the ball high into the air |
| `~` | Water Pool | Translucent blue water (`GL_BLEND`); slows fall and lets the ball float upward |
| `C` | Checkpoint Flag | Blue flag that turns green when touched (`+50` pts) and saves your respawn point |
| `H` | Horizontal Spiky Star | Patrolling hazard moving left & right (rotated via manual `3x3` matrix); hurts on contact |
| `V` | Vertical Spiky Star | Patrolling hazard moving up & down (rotated via manual `3x3` matrix); hurts on contact |

---

## 4. Available Level Themes
Add `NAME` and `THEME:` at the top of any level file to set its title and visual palette:

| Theme Name | Sky Palette | Brick Palette | Background Hills |
|---|---|---|---|
| `day` | Classic Nokia light-blue sky | Classic bright red bricks | Soft green Bézier hills |
| `cave` | Twilight blue sky | Terracotta / dark-red bricks | Deep blue Bézier hills |
| `night` | Deep night navy sky | Slate-blue fortress bricks | Dark navy Bézier hills |
| `forest` | Fresh teal-green sky | Earthy brown bricks | *(Uses night/forest backdrop)* |

Example header inside `levels/level4.txt`:
```text
NAME Stage 4 - Forest Adventure
THEME: forest
```

---

## 5. How to Add a New Level
1. Create a new file inside `levels/` named `level4.txt` (supports `level4.txt` up to `level9.txt`).
2. Add the `NAME` and `THEME:` lines at the top of the file.
3. Draw your 14–16 row maze below using the symbols from Section 3 (making sure floor spikes `^` sit on `#` and ceiling spikes `v` hang below `#`).
4. Run the game — button **`S4`** will appear automatically in the top HUD bar, and key **`4`** will select it!

---

## 6. Course Requirements Mapping (`main.cpp`)
| Requirement | Location in `main.cpp` | Implementation Details |
|---|---|---|
| **R1: 5+ Primitives** | Section 5 (Rendering) | Uses `GL_POINTS`, `GL_LINES`, `GL_LINE_STRIP`, `GL_LINE_LOOP`, `GL_TRIANGLES`, `GL_QUADS`, `GL_POLYGON` |
| **R2: Manual Algorithms** | `drawBresenhamLine`, `drawMidpointCircle` | Bresenham (`GL_POINTS`) draws the HUD divider & locked `EXIT` gate bars; Midpoint Circle (`GL_POINTS`) draws the ball outline & enemy outlines |
| **R3: Transformations** | `drawRings`, `display`, `drawEnemies` | `glPushMatrix`/`glPopMatrix` (`glTranslatef`, `glScalef`) + manual `Matrix3x3` (`makeTranslation3x3`, `makeRotation3x3`, `transformPoint2D`) for enemy rotation |
| **R4: Keyboard** | `keyboard`, `specialKeys` | Normal keys (`W/A/S/D`, `Space`, `P`, `R`, `1..9`, `+/-`, `Esc`) + Special keys (`Arrows`, `F1`, `F11`) |
| **R5: Mouse** | `mouse` | `glutMouseFunc` with Y-coordinate conversion for HUD buttons & temporary Spring Pads |
| **R6: Animation** | `timer`, `main` | `glutTimerFunc(16, timer, 0)` (~60 FPS) with `GLUT_DOUBLE` and `glutSwapBuffers()` |
| **R7: Screen Text** | `drawBitmapText` | `glutBitmapCharacter` for stage title, rings, score, timer, HUD buttons, and `RULES` panel |
| **4.2: Advanced** | `evaluateBezier`, `drawWaterTile` | Bézier curves for rolling background hills + `GL_BLEND` color transparency for water and overlays |
