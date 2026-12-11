# Sokoban — Puzzle Game in C17, SDL3 & SQLite3

**Sokoban** puzzle game developed in **C (C17 standard)** with an **SDL3** graphical interface, map loading via **text files (`.txt`)**, and player data persistence via **SQLite3**.

### Main Project Features
- **Full Gameplay:** Grid-based movement, box pushing, win detection, irreversible deadlock detection (*deadlocks*), and quick reset (*Reset*).
- **Move History:** **Undo / Redo** backed by a dynamic stack. Each game allows **3 undos and 1 hint**; a level reset does not refill them. The move history is stored with a saved game, so Undo and replays still work after a resume.
- **Artificial Intelligence (BFS Solver):** In-game hint calculation (*Hint*) and **optimal solution** generation (unlocked once the level is won).
- **Profiles, Saves & Leaderboards (SQLite3):** Identification by Last Name / First Name (`nom` / `prenom`), saving/resuming an ongoing game, high scores leaderboard per level, and a step-by-step **Replay** player.
- **Profiles:** view your profile (completed levels, saved game), edit your name, or delete the profile with its saves and scores.
- **Characters:** pick your character (default robot + 5 undersea characters), saved per profile. See *Adding a character* below.
- **Level Editor & Customization:** Creation, validation, and export of custom maps (`.txt`), sound effects, and graphical theme switching.

---

## 1. Repository Architecture and Directory Tree

The project is located locally at `~/Study/Projets/Sokoban_gen` and is divided into **3 independent layers** (`core/`, `storage/`, `ui/`). **Agent 1 is the Team Leader** and has unrestricted permission to modify or add any file across the entire repository; the primary agent responsible for each file is indicated directly in front of its name:

```text
Sokoban_gen/
├── Readme.md                               # Project documentation and agent instructions
├── Diagrams/                               # Architecture and UML diagrams (reference only)
├── [Agent 1] CMakeLists.txt                # Build configuration (C17 + SDL3 + SQLite3)
├── [Agent 1] main.c                        # Entry point and main loop
├── externals/                              # External libraries (DO NOT TOUCH)
│   ├── SDL/                                # SDL3 graphics and event engine
│   └── SqLite/                             # SQLite3 database engine (sqlite3.c / sqlite3.h)
├── core/                                   # Pure C engine — Zero SDL3 / SQLite3 dependencies
│   ├── [Agent 2] grid.h / grid.c           # Board matrix, cloning, and memory deallocation
│   ├── [Agent 2] rules.h / rules.c         # Movement rules, win condition, deadlocks, and validation
│   ├── [Agent 1] stack.h / stack.c         # Dynamic stack (Undo / Redo / move export)
│   ├── [Agent 1] bfs.h / bfs.c             # Dynamic queue and BFS solver (Hint & Optimal solution)
│   └── [Agent 1] game.h / game.c           # Global game orchestration (GameState)
├── storage/                                # SQLite3 & File persistence — Zero SDL3 dependencies
│   └── [Agent 3] storage.h / storage.c     # SQLite3 database (profiles, saves, scores) & .txt maps
├── ui/                                     # Graphical and audio interface (SDL3)
│   ├── [Agent 4] assets.h / assets.c       # Procedural textures, built-in bitmap font, and themes
│   ├── [Agent 4] characters.h / characters.c # Playable characters (registry: the only file to edit to add one)
│   ├── [Agent 1] ui_solver.h / ui_solver.c # Runs the BFS solver on a background thread (hint / optimal)
│   ├── [Agent 4] ui_board.h / ui_board.c   # Board rendering, animations, and keyboard controls
│   ├── [Agent 5] ui_hud.h / ui_hud.c       # In-game HUD display (steps, pushes, timer, quotas)
│   ├── [Agent 5] ui_menus.h / ui_menus.c   # Menus, player input, Top Scores, and Replay player
│   ├── [Agent 5] ui_editor.h / ui_editor.c # Level editor interface
│   └── [Agent 5] ui_audio.h / ui_audio.c   # Sound effects management
├── assets/                                 # Static game resources
│   ├── [Agent 2 & Agent 3] levels/         # Level maps (.txt)
│   ├── [Agent 4]           img/            # Sprites and visual themes
│   ├── [Agent 5]           fonts/          # Unused: text uses a built-in 5x7 bitmap font
│   └── [Agent 5]           sfx/            # Unused: sound effects are synthesized in ui_audio.c
└── data/                                   # Runtime-generated game data
    └── [Agent 3]           sokoban.db      # SQLite3 database (players, saves, scores)
```

### Mandatory Architecture Rules
1. **Strict Decoupling:** No `#include <SDL3/...>` is allowed in `core/` or `storage/`. The engine must be able to compile and run tests standalone in the terminal.
2. **SQLite3 Encapsulation:** Only `storage/storage.c` includes `"sqlite3.h"` and executes SQL queries. Other modules (`core/` and `ui/`) only manipulate C structs (`Profile`, `Saved`, `Score`) via the functions exposed in `storage.h`.
3. **Read/Write Separation:** Files in `ui/` read the game state (`const GameState*`) to render on screen and forward actions to the engine; they never directly modify the grid or the database.
4. **File Isolation & Leader Override:** Agents 2, 3, 4, and 5 must work strictly within the files assigned to their respective roles. **Agent 1 (Team Leader)** is exempt from file restrictions and has full authority to inspect, modify, refactor, or create new files anywhere in the repository (`core/`, `storage/`, `ui/`, `assets/`, `CMakeLists.txt`, etc.) as needed. The `externals/` directory must never be modified.

---

## 2. Role Distribution

### Agent 1 (Team Leader): Game Core, Dynamic Data Structures, Solver & Full-Repo Authority
- **Primary Files:** `game.h/.c`, `stack.h/.c`, `bfs.h/.c`, `main.c`, `CMakeLists.txt` — **plus unrestricted access to modify any existing file or add any new file/module across the entire project.**
- **Design Responsibilities:**
    - **Team Leadership & Global Control:** As project leader, Agent 1 can edit any file owned by Agents 2–5, adjust shared headers/APIs, create new files or helper modules anywhere in `Sokoban_gen/`, and coordinate cross-module integration.
    - Core **`GameState`** struct, game status management (**`GameStatus`**: playing, paused, won, deadlock), timer, level progression, and main loop (`main.c`).
    - Dynamic stack **`MvtPile`** (`MvtCellule`) and full **Undo / Redo** mechanism with quota management and conversion of move history into a move string (`to_string`).
    - Dynamic queue **`BfsFile`** (`BfsCellule`), visited-states tracking, and Breadth-First Search (**BFS**) algorithm for hint calculation (*Hint*) and optimal pathfinding.
    - Header centralization (`.h`), shared build configuration (`CMakeLists.txt` linking SDL3 and SQLite3, adding new source files if created), and memory verification (Valgrind / ASan).

### Agent 2: Grid Engine & Game Rules (`core/`)
- **Files:** `grid.h/.c`, `rules.h/.c`
- **Design Responsibilities:**
    - Dynamic allocation, cloning (`grid_clone`), and memory deallocation of the **`Grid`** matrix (`Cases**`), as well as managing **`Position`** and **`Directions`**.
    - Movement and collision rules (walls, pushing a single box, overlapping state transitions `PLAYER_ON_TARGET` and `BOX_ON_TARGET`, executing a sequence of moves).
    - Win detection (`grid_won`), irreversible deadlock detection (`grid_lost` / *deadlocks*), level reset (*Reset*), and structural validation of grids created in the editor.

### Agent 3: SQLite3 Database, Levels & Leaderboards (`storage/`)
- **Files:** `storage.h/.c`
- **Design Responsibilities:**
    - Initialization, automatic table creation, and clean closure of the **SQLite3** database (`data/sokoban.db`) using prepared statements (`sqlite3_prepare_v2`).
    - Management of the **`Profile`** table (identification by last name `nom` and first name `prenom`) and the **`Saved`** table (saving/resuming an ongoing game with `grid_state` serialization).
    - Management of the **`Score`** table: saving scores, updating when a record is beaten, leaderboard sorting per level (`ORDER BY best_steps ASC, best_time ASC`), tracking completed levels (to unlock the optimal solution), and storing `replay_moves`.
    - Scanning the `assets/levels/` directory (default and custom levels), loading maps (`.txt`), and exporting levels created in the editor to new `.txt` files.

### Agent 4: Graphical Interface — Board, Animations & In-Game Controls (`ui/`)
- **Files:** `ui_board.h/.c`, `assets.h/.c`
- **Design Responsibilities:**
    - Initializing the **SDL3** window and renderer, and managing graphical assets (wall, floor, target, box, player textures, and visual themes).
    - Automatic scaling and centering of the **`Grid`** on screen regardless of level size (including upon window resize).
    - Board rendering, orienting the player sprite according to **`Directions`**, visual rendering of the hint (*Hint*), and smooth movement animations between two tiles.
    - Capturing in-game keyboard controls (movement, Undo, Redo, Reset, Hint, Pause shortcuts) translated into engine calls.

### Agent 5: Graphical Interface — Menus, HUD, Audio & Editor (`ui/`)
- **Files:** `ui_menus.h/.c`, `ui_hud.h/.c`, `ui_editor.h/.c`, `ui_audio.h/.c`
- **Design Responsibilities:**
    - Text rendering (**SDL3_ttf** / SDL3) and **in-game HUD** display (step and push counters, timer, remaining Undo and Hint quotas).
    - Navigation screens and mouse/text-input event handling: startup Last Name / First Name form, level selection, theme selector, help/controls screen, Pause menu, Victory screen, and Top Scores leaderboard.
    - Step-by-step player (play, pause, speed) to visualize a record's **Replay** and the **Optimal Solution** after winning.
    - Sound effects integration (footsteps, box push, victory) and full graphical interface for the **Level Editor** (tile palette, dimension selection, testing, and saving).

---

## 3. Inter-Module Communication (Function Calls & `#include`)

### How to Include Other Agents' Files
The `CMakeLists.txt` file configures the `Sokoban_gen/` root as a global include directory. **All `#include` directives referencing another module must start from the project root**, never using `../`:

```c
#include "core/grid.h"
#include "core/rules.h"
#include "core/game.h"
#include "storage/storage.h"
#include "ui/ui_board.h"
```

**Allowed Dependency Direction:**
`ui/` $\rightarrow$ may call `core/` and `storage/` | `storage/` $\rightarrow$ may call `core/` (and `sqlite3.h`) | `core/` $\rightarrow$ **never calls** `ui/` or `sqlite3.h`.

---

### Who Calls What (Interactions Across the 5 Roles)

- **Agent 1 (`game.c`, `bfs.c`, `main.c`, and any leader-added/modified files) calls:**
    - **Global Leader Access:** May directly inspect, modify, or extend any file across `core/`, `storage/`, `ui/`, `assets/`, and `CMakeLists.txt`.
    - **To Agent 2 (`#include "core/grid.h"`, `"core/rules.h"`):**
        - In `bfs.c`: calls `grid_clone()` to duplicate a state without modifying the active game, `rules_move()` to test all 4 directions, `grid_won()` to detect the solution, `grid_lost()` to prune dead ends, and `grid_free()` to release explored states.
        - In `game.c`: calls `rules_move()`, `rules_apply_sequence()` (Redo / Replay), `grid_won()`, `grid_lost()`, and `grid_free()`.
    - **To Agent 3 (`#include "storage/storage.h"`):**
        - In `main.c`: calls `storage_init_db("data/sokoban.db")` on startup and `storage_close_db()` on exit.
        - In `game.c`: calls `storage_load_level()` on level start/reset, `storage_save_game()` / `storage_load_game()` for ongoing game persistence in SQLite3, and `storage_update_score()` upon victory (passing `replay_moves` generated by `stack_to_string()`).
    - **To Agent 4 & Agent 5 (`#include "ui/..."`):**
        - In `main.c`: calls `assets_init()` / `assets_free()`, then delegates rendering and event handling to `ui_board_*`, `ui_hud_*`, `ui_menus_*`, and `ui_editor_*` based on the active screen.

- **Agent 2 (`grid.c`, `rules.c`) calls:**
    - **No files from any other role.** It is the independent foundation of the project (standard C only: `<stdlib.h>`, `<stdbool.h>`). All other roles use its types (`Grid`, `Cases`, `Position`, `Directions`) and functions.

- **Agent 3 (`storage.c`) calls:**
    - **To SQLite3 (`#include "sqlite3.h"`):**
        - Opens the connection and executes `CREATE TABLE IF NOT EXISTS`, `SELECT`, `INSERT`, and `UPDATE` statements using prepared queries (`sqlite3_prepare_v2`, `sqlite3_bind_*`, `sqlite3_step`, `sqlite3_finalize`).
    - **To Agent 2 (`#include "core/grid.h"`):**
        - Calls `grid_create(rows, cols)` when loading a `.txt` level file or an SQLite3 save, populates the `Cases` cells, reads dimensions and cells from a `const Grid*` to serialize `grid_state` or export a level, and calls `grid_free()` on error.

- **Agent 4 (`ui_board.c`, `assets.c`) calls:**
    - **To Agent 1 (`#include "core/game.h"`):**
        - Reads `const GameState*` (`grid`, `player_dir`, `hint_dir`, `status`) to draw the board and the hint.
        - Translates keyboard inputs into direct engine calls: `game_move()`, `game_undo()`, `game_redo()`, `game_reset()`, and `game_request_hint()`.
    - **To Agent 2 (`#include "core/grid.h"`):**
        - Reads `grid->rows`, `grid->cols`, and grid cells to calculate display scaling, center the map, and animate movement between two `Position` coordinates.
    - **To Agent 5 (`#include "ui/ui_audio.h"`):**
        - Calls `ui_audio_play()` (footstep or box-push sound) immediately after a successful `game_move()`.

- **Agent 5 (`ui_menus.c`, `ui_hud.c`, `ui_editor.c`, `ui_audio.c`) calls:**
    - **To Agent 1 (`#include "core/game.h"`):**
        - In `ui_hud.c`: reads `const GameState*` (`steps`, `pushes`, `elapsed_time`, `undo_remaining`, `hint_remaining`).
        - In `ui_menus.c`: calls `game_start_level()`, `game_resume_saved()`, `game_get_optimal_solution()` (after victory), and `game_step_replay()` to animate replays.
    - **To Agent 2 (`#include "core/grid.h"`, `"core/rules.h"`):**
        - In `ui_editor.c`: calls `grid_create()` to initialize a blank grid, `rules_validate_grid()` before allowing saving, and `grid_free()` when closing the editor.
    - **To Agent 3 (`#include "storage/storage.h"`):**
        - In `ui_menus.c`: calls `storage_load_or_create_profile()`, `storage_list_levels()`, `storage_is_level_completed()`, and `storage_get_top_scores()`.
        - In `ui_editor.c`: calls `storage_save_custom_level()` to save a newly created map into `assets/levels/`.
    - **To Agent 4 (`#include "ui/assets.h"`, `"ui/ui_board.h"`):**
        - Uses fonts/textures loaded by `assets.h` and calls `ui_board_render()` to display the preview in the editor and the replay player.

### Method for Parallel Work Without Blocking
Each agent writes and commits **their function prototypes in their `.h` files** first, accompanied by empty stub functions (*stubs*) in their `.c` files. This allows everyone from the very beginning to `#include` each other's `.h` headers and compile the entire project without waiting for the internal implementation of other roles to be finished. As Team Leader, **Agent 1** can step in at any point to adjust headers, add missing files, or resolve integration blockers across any module.

---

## 4. Data Format (Level Files & SQLite3 Database)

### 1. Level Maps (`assets/levels/level_01.txt`)
Standard ASCII representation: `#` (Wall), `@` (Player), `$` (Box), `.` (Target), `*` (Box on target), `+` (Player on target), `' '` (Floor).

### 2. SQLite3 Database (`data/sokoban.db`)
Automatically created on startup by `storage_init_db()` with 3 tables:

```sql
CREATE TABLE IF NOT EXISTS Profile (
    id         INTEGER PRIMARY KEY AUTOINCREMENT,
    nom        TEXT NOT NULL,
    prenom     TEXT NOT NULL,
    created_at DATETIME DEFAULT CURRENT_TIMESTAMP,
    character_id INTEGER NOT NULL DEFAULT 0,
    UNIQUE(nom, prenom)
);

CREATE TABLE IF NOT EXISTS Saved (
    profile_id     INTEGER PRIMARY KEY,
    level_id       INTEGER NOT NULL,
    grid_state     TEXT NOT NULL,
    steps          INTEGER NOT NULL,
    pushes         INTEGER NOT NULL,
    elapsed_time   INTEGER NOT NULL,
    undo_remaining INTEGER NOT NULL,
    hint_remaining INTEGER NOT NULL,
    moves          TEXT NOT NULL DEFAULT '',
    FOREIGN KEY (profile_id) REFERENCES Profile(id)
);

CREATE TABLE IF NOT EXISTS Score (
    profile_id   INTEGER NOT NULL,
    level_id     INTEGER NOT NULL,
    best_steps   INTEGER NOT NULL,
    best_pushes  INTEGER NOT NULL,
    best_time    INTEGER NOT NULL,
    replay_moves TEXT NOT NULL,
    PRIMARY KEY (profile_id, level_id),
    FOREIGN KEY (profile_id) REFERENCES Profile(id)
);
```

Databases created by older versions are upgraded automatically on startup (missing `character_id` / `moves` columns are added).

### 3. Differences from the UML diagrams (`Diagrams/`)
- `GameStatus.LOST` in the class diagram is `GAME_STATUS_DEADLOCK` in code; the code also has `MENU`, `REPLAY` and `EDITOR`.
- `Profile.username` in the class diagram is the pair `nom` / `prenom` in code.

---

## 4b. Controls & Characters

| Action | Keys |
|---|---|
| Move | Arrow keys, or the W/A/S/D key positions (WASD on QWERTY, **ZQSD on AZERTY**) |
| Undo (3 per game) | U, Backspace, Ctrl+Z |
| Redo | Y, Ctrl+Y |
| Hint (1 per game) | H — computed in the background, the window never freezes |
| Reset | R |
| Pause / menu | Esc or P |
| Mute | M |

### Adding a character
Edit **only** `ui/characters.c`:
1. Write a draw function: `static void draw_xxx(SDL_Renderer *r, const ThemePalette *p, float cx, float cy, float s, Directions dir, float t)` — `(cx, cy)` is the tile centre, `s` the tile size, `dir` the facing direction, `t` the time in seconds.
2. Append one line to the `CHARACTERS[]` table: `{"Name", "Short tagline", draw_xxx},`.

The selection screen, the board and the saved profile choice pick it up automatically. Always append at the end: profiles store the table index, and index 0 is the default.

---

## 5. Git Workflow (Strictly Local in `~/Study/Projets/Sokoban_gen`)

This repository operates **strictly locally** inside `~/Study/Projets/Sokoban_gen` (there is no remote repository, so **never** run `git clone`, `git pull`, or `git push`). The `main` branch is reserved for stable, validated snapshots; **all agent development takes place locally on the `working` branch.**

### 1. Initial Local Setup (ONLY ONE TIME — SKIP IF ALREADY ON `working`)
```bash
cd ~/Study/Projets/Sokoban_gen
git status
git checkout working
```
*(If `working` does not exist yet, create and switch to it locally with `git checkout -b working`. Verify with `git branch` that `* working` is selected.)*

### 2. Before Each Work Session (EVERY TIME AN AGENT STARTS OR RESUMES WORK)
Ensure you are inside the local project directory on the `working` branch and inspect recent local commits before modifying any files:
```bash
cd ~/Study/Projets/Sokoban_gen
git checkout working
git status
git log -n 5 --oneline
```

### 3. Saving Your Work Locally (EVERY TIME BEFORE FINISHING A TASK)
Agents 2–5 must stage **only** the files belonging to their assigned role (while **Agent 1**, as Team Leader, may stage and commit changes or newly created files across any directory). Record a clear local commit on `working` so the next agent has a clean working tree:
```bash
git add path/to/your_file.c path/to/your_file.h
git commit -m "feat(agent-role): short description of the feature"
```
*(Do **not** run `git push` or `git pull`—all version control stays strictly local in `~/Study/Projets/Sokoban_gen`.)*

---

## 6. Building the Project (IF YOU WANT TO TEST THINGS, MAKE SURE YOU TEST THING TIME TO TIME)

From the root of `~/Study/Projets/Sokoban_gen`:

```bash
cmake -B build
cmake --build build
./build/Sokoban
```

*(Remember to compile regularly to verify there are no compiler warnings or linker errors between modules.)*

### Supported platforms
The game builds and runs on **Linux** (GCC/Clang) and **Windows** (MSYS2 UCRT64 or Visual Studio 2022).
Every push to GitHub is built and tested on all three by `.github/workflows/build.yml` (see the **Actions** tab).
The game finds its `assets/` and `data/` folders by itself, so on Windows you can also double-click `build\Sokoban.exe`.

**Visual Studio 2022:** open the folder in Visual Studio (CMake project) or run `cmake -B build` then `cmake --build build --config Release` in a Developer prompt.

### Building on Windows (MSYS2 **UCRT64** terminal)
Install the toolchain once, then configure **before** building:
```bash
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja git
cmake -B build -G Ninja
cmake --build build
./build/Sokoban.exe
```
If `cmake` itself says `Permission denied`, the CMake install is broken or blocked: reinstall it with
`pacman -S mingw-w64-ucrt-x86_64-cmake`, close and reopen the UCRT64 terminal, and check that
`which cmake` prints `/ucrt64/bin/cmake`. Antivirus software can also block it.

### Troubleshooting: "Permission denied"
- **Copied folder instead of a fresh clone:** a `build/` folder made on another computer remembers that computer's paths. Delete it and build again: `rm -rf build && cmake -B build && cmake --build build`.
- **Cloned with `sudo`:** the files then belong to root. Fix ownership with `sudo chown -R "$USER" Sokoban_Demo`, or clone again without `sudo`.
- **Project on a USB stick, a Windows drive, or extracted from a ZIP:** these often can't run programs. Copy the project into your home folder (or run `chmod +x build/Sokoban`).
- **Run the game from the project root** (`./build/Sokoban`), so it finds `assets/` and can create `data/sokoban.db`.

