# STUD.Pro V8i Open — User Guide

This guide walks you through launching, modeling, analyzing, and inspecting results in **STUD.V8i Open** (a native C++20 + Qt 6 Widgets + OpenGL ES 3.0 clone of STUD.Pro V8i SS5).

---

## 1. Launch the App

Run the prebuilt binary:

```bash
/home/aj/two_factor/stud_v8i_clone/build/StudV8iClone
```

It runs natively on Wayland via `qt6-wayland`. To force a specific Qt platform if needed:

```bash
QT_QPA_PLATFORM=wayland /home/aj/two_factor/stud_v8i_clone/build/StudV8iClone
```

On startup, the app automatically loads a ready-to-run **2-bay × 2-story RC portal space frame** (`18` joints, `26` members, `6` fixed base supports, and `4` load cases including a combination).

---

## 2. Screen Layout Tour

| Area | Location | What It Does |
| :--- | :--- | :--- |
| **Menu Bar** | Top | `File`, `View`, `Geometry`, `Commands`, `Analyze`, `Mode`, `Help`. |
| **Standard Toolbar** | Top row | `New`, `Open .STD`, `Save .STD`, `Command File (.STD)`, `Run Analysis (F5)`, and the active **Load Case** dropdown. |
| **View Toolbar** | Second row | Camera presets (`Isometric`, `Front`, `Right`, `Top`, `Zoom Fit`), display toggles (`3D Rendered Sections`, `Joint Numbers`, `Member Numbers`, `Supports`, `Loads`), and result overlays (`Deflection`, `Bending Moment (Mz)`, `Shear Force (Fy)`, `Unity Check Colors`). |
| **Cursor Toolbar** | Far left edge | Picking mode (`Select`, `Nodes Cursor`, `Beams Cursor`) and quick actions (`Add Joint`, `Add Member`, `Assign Support`, `Add Load`). |
| **Page Control Rail** | Left panel | Switches between **Modeling** (`Job Info`, `Nodes`, `Beams`, `Property`, `Support`, `Material`, `Load & Definition`, `Analysis Commands`) and **Post** (`Displacement`, `Reactions`, `Forces`, `Unity Check`), plus a shortcut button to open the `.STD` editor. |
| **3D Viewport** | Center | OpenGL ES 3.0 view with ground grid, axes triad, extruded sections, supports, load arrows, deformed curves, BMD/SFD ribbons, and a top-right HUD showing peak displacement/moment. |
| **Data Area** | Right panel | Classic V8i spreadsheet tables synced with the active Page Control item and 3D viewport selection. |
| **Output Console** | Bottom dock | Logs file loads, active solver backend, stiffness matrix stats, peak results, equilibrium residuals (`ΣF`), and solve time. |

---

## 3. Quick Start (First Analysis in 30 Seconds)

1. Launch `StudV8iClone` — the default 2-bay, 2-story frame appears in the 3D viewport.
2. Check the **Load Case** dropdown on the Standard Toolbar:
   - `LC 1: DEAD LOAD` (self-weight + beam UDLs)
   - `LC 2: LIVE LOAD` (beam UDLs)
   - `LC 3: LATERAL WIND X` (nodal lateral forces at joints 7, 10, 13, 16)
   - `LC 4: 1.2DL + 1.2LL + 1.2WL` (linear combination)
3. Press **`F5`** (or click the green **Run Analysis** icon, or `Analyze → Run Analysis`).
4. The app solves all primary load cases and combinations, prints the log in **Output Console**, turns on the **Deflection** overlay, and switches to **Post** mode.
5. Switch the **Load Case** dropdown to `LC 4: 1.2DL + 1.2LL + 1.2WL` to see combined lateral sway and gravity bending.
6. Toggle **Bending Moment (Mz)**, **Shear Force (Fy)**, or **Unity Check Colors** on the View Toolbar.

---

## 4. Classic V8i Mouse Cursors & 3D Controls

| Action | Input |
| :--- | :--- |
| **Select single joint/member** | Left-click (`Ctrl+Click` adds/toggles multi-selection) |
| **Rubber-band box select** | Left-drag in **Geometry / Nodes / Beams Cursor** (`Ctrl` adds to selection) |
| **Orbit camera** | Right-drag (or Left-drag when in **Orbit Cursor**) |
| **Pan camera** | Middle-drag, `Shift` + Right-drag, or `Alt` + Left-drag |
| **Zoom** | Mouse wheel |
| **Context menu** | Right-click (no drag) anywhere in the 3D viewport |
| **Delete selected** | `Delete` key (or trash icon) |
| **Cancel active cursor / Exit assign mode** | `Esc` (returns to **Geometry Cursor**) |
| **Zoom Fit** | `Ctrl+F` or the `Zoom Fit` toolbar button |
| **Standard Views** | `View` menu or View Toolbar (`Isometric`, `Front +Z`, `Right +X`, `Top +Y`, plus `Back -Z` / `Left -X` in the menu) |
| **Scale Deformed / BMD / SFD** | `View → Scale Factors...` |

### Cursor Modes (`Select` Menu or Left Cursor Toolbar)
- **Geometry Cursor:** Picks/box-selects both joints and members.
- **Nodes Cursor:** Picks/box-selects joints only.
- **Beams Cursor:** Picks/box-selects members only.
- **Orbit Cursor:** Left-drag rotates the camera.
- **Add Joint Cursor:** Click anywhere on the ground grid (snaps to `0.5 m`) to place a new joint.
- **Add Beam Cursor:** Click Node A → dashed preview follows the mouse → click Node B to draw a member (`Esc` to stop).

### Classic "Use Cursor To Assign" Workflow
- **Property page:** Pick a section (`R1`, `R2`, ...), choose **`Assign To Selected Beams`**, **`Use Cursor To Assign`**, or **`Assign To View`**, and click **`Assign`**. In cursor mode, click any beam in 3D to stamp it immediately — blue **`R1`, `R2`, ...** labels update live (toggle with the **`R1`** button on the View Toolbar).
- **Support page:** Choose `FIXED` / `PINNED` / `ROLLER Y`, choose **`Assign To Selected Nodes`** or **`Use Cursor To Assign`**, and click **`Assign`**.
- **Load & Definition page:** Pick a primary Load Case, set direction + `w (kN/m)`, and click **`Use Cursor To Assign`** to click UDLs straight onto beams in 3D.

### `Select` Menu Helpers
- **`Beams Parallel To → X / Y / Z`** — instantly grab all X-beams, columns (`Y`), or Z-beams.
- **`By All → Nodes / Beams`**, **`By List...`** (e.g. `1 TO 6 13 14`), **`Invert Selection`**, and **`Clear Selection`**.

> **Note:** **3D Rendered Sections** automatically turns off visually whenever `Deflection`, `Bending Moment (Mz)`, or `Shear Force (Fy)` is toggled on so the diagrams stay clearly visible over the frame centerline. Turn those overlays off to see the solid extruded prisms again.

---

## 5. Modeling Workflow

Use the **Modeling** tab on the left Page Control rail:

### A. Edit via Tables & Dialogs
- **Nodes (Joints):** Click `Nodes` on the rail. Double-click any `X`, `Y`, or `Z` cell to edit coordinates live (the 3D viewport updates immediately). Click **`+ Add Joint`** to add a new joint at `(0, 0, 0)` and then type its coordinates.
- **Beams (Members):** Click `Beams` on the rail. Select a row to highlight the member in 3D, or click **`+ Add Member`** to append a member connecting joints `1 → 2` (for assigning arbitrary `Node A`/`Node B` or property/material IDs quickly, use the `.STD` editor below).
- **Properties (Sections):** Click `Property` → **`+ Define Section Property...`** to define:
  - **Rectangular (Concrete):** depth `YD`, width `ZD`
  - **Circular:** diameter `YD`
  - **I-Section (Steel):** depth `YD`, flange width `ZD`, flange thickness `tf`, web thickness `tw`
- **Supports:** Click `Support` → **`+ Assign Support...`**, pick a **Joint ID**, and choose `Fixed`, `Pinned`, `Roller Y`, or `Fixed But (Custom)` with individual `FX / FY / FZ / MX / MY / MZ` checkboxes.
- **Loads:** Click `Load & Definition` → **`+ Add Load Item...`**, choose a primary Load Case, select **Member Uniform Load (UNI)** or **Nodal Force Load**, enter the target Beam/Joint ID, direction (`GX/GY/GZ` global or `X/Y/Z` local), and magnitude.
- **Re-run Analysis:** Any edit invalidates previous results (the status bar switches to `Analysis: NOT RUN`). Press **`F5`** to re-solve.

### B. Edit Directly via `.STD` Command File (Fastest for Full Models)
Press **`Ctrl+E`** (or click **Command File (.STD)** at the bottom of the Page Control rail).

- Features syntax highlighting and line numbers.
- Edit any STUD command directly and click **`Save & Sync to Model`** to parse your changes straight into the 3D viewport and Data Area tables.
- Use `File → Save .STD File...` (`Ctrl+S`) and `File → Open .STD File...` (`Ctrl+O`) to save/load `.std` files on disk.

---

## 6. Supported `.STD` Syntax Reference

Units are `METER` and `KN` by default (`Y` is vertical up). Comments start with `*`.

```text
STUD SPACE
UNIT METER KN

JOINT COORDINATES
1 0 0 0; 2 6 0 0; 3 0 3.5 0; 4 6 3.5 0

MEMBER INCIDENCES
1 1 3; 2 2 4; 3 3 4

DEFINE MATERIAL START
ISOTROPIC CONCRETE
E 2.5e+07
POISSON 0.2
DENSITY 25.0
END DEFINE MATERIAL

MEMBER PROPERTY
1 2 PRIS YD 0.45 ZD 0.45
3 PRIS YD 0.50 ZD 0.30

CONSTANTS
MATERIAL CONCRETE ALL

SUPPORTS
1 2 FIXED
* Also supported: PINNED, ROLLER, or FIXED BUT FX FZ MX MY MZ

LOAD 1 LOADTYPE Dead TITLE DEAD LOAD
SELFWEIGHT Y -1.0
MEMBER LOAD
3 UNI GY -18.0

LOAD 2 LOADTYPE Wind TITLE WIND X
JOINT LOAD
3 FX 25.0

LOAD COMB 3 1.2DL + 1.2WL
1 1.2 2 1.2

PERFORM ANALYSIS PRINT ALL
FINISH
```

Lists support `TO`, `BY`, and `ALL` (for example: `1 TO 12`, `1 TO 11 BY 2`, `ALL`). A full working sample is in [samples/portal_space_frame.std](file:///home/aj/two_factor/stud_v8i_clone/samples/portal_space_frame.std).

> **Note:** In the `.STD` parser, `MEMBER PROPERTY` currently supports `PRIS` / `PRISMATIC` with `YD`, `ZD`, or custom `AX / IX / IY / IZ`. `MEMBER LOAD` supports `UNI` / `UNIFORM`.

---

## 7. Reading Postprocessing Results

After pressing **`F5`**, switch between pages in the **Post** panel (or via `Mode → Postprocessing`):

- **Displacement:** Nodal translations `(X, Y, Z)` in **mm** and rotations `(Rx, Ry, Rz)` in **mrad**.
- **Reactions:** Support reaction forces `(FX, FY, FZ)` in **kN** and moments `(MX, MY, MZ)` in **kN·m**.
- **Forces:** Local member end forces at both ends (`Node A` and `Node B`) — axial `FX`, shears `FY/FZ`, torsion `MX`, moments `MY/MZ`.
- **Unity Check:** Simplified allowable-stress ratio estimate per member (`PASS` in green when `≤ 1.0`, `FAIL` in red when `> 1.0`).
- **Foundation → Isolated Footings:** Auto-sizes concrete footings directly from the active load case's support reactions and renders 3D footing pads beneath the columns (toggle anytime with the **3D Isolated Footings** button on the View Toolbar):
  - Choose **`IS 456:2000`** or **`ACI 318-19`**.
  - Set `SBC` (safe bearing capacity, kPa), `fck / f'c`, `fy`, founding depth `Df`, minimum overall depth `D`, bottom bar diameter `Ø`, and `Load Factor` (`1.0x` for a factored combination like `LC 4`, or `1.5x` for unfactored service loads).
  - Click **`Design Isolated Footings`** to auto-size `L × B × D`, check bearing pressure, partial uplift, one-way shear, punching shear, flexural steel spacing (`Ø12 @ ... c/c`), and total concrete volume (`m³`).
  - Click any row in the footing table to highlight that footing pad in 3D (red pads indicate `FAIL` or `UPLIFT`).
- **Unity Check Colors** (View Toolbar):
  - Green: `< 0.50`
  - Blue: `0.50 – 0.85`
  - Amber: `0.85 – 1.00`
  - Red: `> 1.00`
- **Equilibrium Check (Output Console):** For every primary load case, verify `EqRes ΣF=(...)` is close to `0.0000 kN`. That confirms applied loads and support reactions balance cleanly.

---

## 8. Keyboard Shortcuts

| Shortcut | Action |
| :--- | :--- |
| `Ctrl+Z` | Undo last edit (up to 50 steps) |
| `Ctrl+Y` / `Ctrl+Shift+Z` | Redo |
| `Ctrl+N` | New default portal space frame |
| `Ctrl+O` | Open `.STD` file |
| `Ctrl+S` | Save `.STD` file |
| `Ctrl+E` | Open `.STD` Command File Editor |
| `Ctrl+F` | Zoom Fit |
| `F5` | Run Analysis |
| `Ctrl+Q` | Quit |

---

## 9. Troubleshooting & Tips

- **"No supports defined" / "Stiffness matrix is singular or unstable"**: Add supports (`Support` page or `SUPPORTS` block in `.STD`) and confirm every joint is connected with no unrestrained rigid-body motion (for 3D `SPACE` frames, watch out for free torsional rotation about a member's own axis on roller/pinned chains).
- **Edits in `.STD` editor didn't show up**: Make sure you clicked **`Save & Sync to Model`** (not just `Close`), and check the **Output Console** for any parse warnings.
- **Diagrams look too small or too large**: Open `View → Scale Factors...` and adjust **Deformed Shape Scale** or **BMD / SFD Scale**.
- **Enable Eigen3 / SuiteSparse later** (optional, for much larger models):
  ```bash
  sudo pacman -S cmake eigen suitesparse
  cd /home/aj/two_factor/stud_v8i_clone/build
  qmake6 ../StudV8iClone.pro && make -j$(nproc)
  ```
  The status bar and Output Console will automatically switch from `Built-in C++20 Sparse RCM-Skyline LDL^T` to `Eigen3` or `SuiteSparse`.
