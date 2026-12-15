# DAEDALUS Studio

A native C++20 workbench for reproducing game bugs with recorded inputs, frame captures and automated checks. The first engineering preview pairs a Windows desktop application with **Switchyard**, a small playable 3D test chamber.

## Build and test

Clone this repository with Git. The Windows desktop build uses Git metadata to identify the exact source revision. Use CMake 3.20 or newer and a C++20 compiler. On Windows, run the commands from an x64 developer shell with the Windows SDK and Git on PATH.

```sh
git clone https://github.com/Khannathan/DAEDALUS.git
cd DAEDALUS
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

On Windows, launch `build/DAEDALUS.exe`. On Linux, the game builds as a headless replay runner. The simulation, software renderer and evidence checks have been tested on Linux. The Windows desktop application has been cross-compiled and still needs a native Windows test.

## Play Switchyard

Press **F5** in Studio. Roll onto the circular pressure plate, pass the timed gate and reach the checkered finish. Use WASD or the arrow keys to roll, Space to brake, Tab to toggle the overhead camera, P to pause, R to reset and Escape to exit.

## Reproduce the fault

Press **F6** in Studio to compare a frame-counting gate against a fixed 120 Hz simulation clock. Both receive the same input trace over eight simulated seconds. Captures show the gate two seconds after the pressure plate activates.

| Simulated render rate | 180-frame gate | Fixed gate | Exit with fixed gate |
| --- | --- | --- | --- |
| 30 FPS | 6.000 s | 3.000 s | Tick 418 |
| 60 FPS | 3.000 s | 3.000 s | Tick 418 |
| 120 FPS | 1.500 s | 3.000 s | Tick 418 |

The 120 FPS reference run should miss the exit. The fixture/frame-clock branch deliberately makes that defect the default for the sample. Run the passing suite on main.

For a standalone Linux comparison, run both targets from the project root.

```sh
./build/ClockFixture --replay build/route.txt build/before
./build/Switchyard --replay build/route.txt build/after
./build/EvidenceChecks build
```

Each replay emits a bitmap, a CSV event log and a table of frame rates, gate durations and exit ticks. The Studio comparison also saves a run manifest with SHA-256 checksums. Use `python tools/verify.py PATH_TO_RUN` to verify a complete Studio run.

## Local workspaces

Studio uses a local Git bundle to create task worktrees. Commit edits in a task before building it. Restore creates a fresh worktree at the last passing revision. Builds and executables use your normal account permissions, so only run trusted code. Keep generated bundles, local task folders and evidence outside version control.
