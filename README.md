# STUD.Pro V8i Open (SS5 Clone)

Native **C++20 + Qt 6 Widgets + OpenGL ES 3.0** structural frame analysis app styled after STUD.Pro V8i SS5.

## Features
- **Classic V8i SS5 UI** (native Wayland via `qt6-wayland`):
  - Top menus, Standard/View/Cursor toolbars, procedural vector icons
  - Left **Page Control rail** (Modeling & Postprocessing modes)
  - Center **3D Viewport** (`QOpenGLWidget`, OpenGL ES 3.0 shader path with desktop OpenGL 3.3 Core compatibility)
    - Extruded 3D structural sections, support symbols, nodal/UDL load arrows
    - Postprocessing overlays: Deformed shape, Bending Moment Diagram (`Mz`), Shear Force Diagram (`Fy`), Unity Check color map
    - Orbit (left/right-drag), Pan (middle/Shift-drag), Zoom (wheel), click-to-pick joints and members
  - Right **Data Area** spreadsheet tables (editable Joint coordinates, Members, Properties, Supports, Materials, Loads, Displacements, Reactions, Member End Forces, Unity Check)
  - Built-in **`.STD` Command File Editor** with syntax highlighting, line numbers, and two-way sync (`Model ↔ .STD`)
  - Bottom dockable **Output Console**
- **3D Frame Direct Stiffness Solver** (`6 DOFs/node`):
  - Auto-selects best installed backend:
    1. **SuiteSparse** (`CHOLMOD` / `UMFPACK`) when `HAVE_SUITESPARSE`
    2. **Eigen3** (`SimplicialLDLT` / `SparseLU`) when `HAVE_EIGEN`
    3. **Built-in C++20 Sparse RCM-Skyline `LDL^T`** (zero dependencies — works out of the box)
  - Supports `SELFWEIGHT`, `JOINT LOAD`, `MEMBER LOAD UNI` (local & global), and linear `LOAD COMB` superposition
  - Verifies full global equilibrium `ΣF` and `ΣM`

## Build & Run

### Option 1: `qmake6` (works immediately with Qt 6 installed)
```bash
mkdir -p build && cd build
qmake6 ../StudV8iClone.pro
make -j$(nproc)
./StudV8iClone
```

### Option 2: `cmake` (optional — auto-detects Eigen3 & SuiteSparse)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

To enable Eigen3 and SuiteSparse on Arch Linux:
```bash
sudo pacman -S cmake eigen suitesparse
```

## Sample Input
- `samples/portal_space_frame.std` — 2-bay, 2-story RC portal space frame with DL, LL, Wind X, and `1.2DL + 1.2LL + 1.2WL` combination (loaded by default at startup).
# stud
