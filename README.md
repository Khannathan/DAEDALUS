# DAEDALUS Studio 0.3.0 Preview

Mission Control runs one Switchyard objective through development, testing, independent review and a local decision. The original Agent desk remains available for manual work.

## First run on Windows x64

1. Extract the entire archive to a new writable folder with a short path. Keep older installations and their local folders intact. Each extraction manages its own repository and history. Run DAEDALUS.exe as your usual Windows user.
2. Select Mission Control, then Rehearse. A scripted edit adds a REHEARSAL label to a disposable Git task. Git, CMake, CTest and replay processing run locally. No client is contacted. The review verdict is simulated. Select Playtest to see the label, then Escape to exit the game. Accept locally is disabled for rehearsals.
3. Select New objective. The starter goal adds a final-second hint. Change it or enter a small Switchyard objective. Choose developer roles, a correction limit and a usage-limit policy. Start mission opens a confirmation with the local client paths.
4. On a passing review, use View diff to inspect the cumulative patch and feedback. Playtest launches that verified build. Choose Request changes to use a remaining correction, Archive to leave the branch unaccepted, or Accept locally to make the verified commit the starting point for future missions. Nothing is published. Close Mission Control and press F5 to play the accepted build.
5. Mission files holds prompts, replies, logs and evidence. If a client stops, check the newest log and resume from the saved stage. Keep enough free space for separate builds and worktrees. Stop mission can interrupt a process. If a commit was interrupted or files changed, the checkout is preserved and Studio can refuse to resume. Inspect local/tasks before archiving the task.

## Limits and prerequisites

The Windows rehearsal and live builds require Git, CMake 3.20+, CTest, a C++20 compiler and Windows SDK. Ensure git.exe, cmake.exe and ctest.exe are on PATH. Try Smoke-Test.cmd for local executable checks without an AI session or compiler. The reference gate failure at 120 FPS is intentional.

Live work additionally needs the official codex.exe and claude.exe on PATH. Sign in separately with the clients. Check codex login status and claude auth status before starting. Studio checks for ChatGPT and Claude.ai login and common API environment overrides. It does not manage tokens, plan balances, billing limits or paid overages. Check each client's account and billing settings. A changed CLI flag or status format can pause the preview.

Start mission sends the objective, four game files and relevant diagnostic text to your installed clients. Keep secrets out of the project, logs and prompts. Studio calls codex exec with a read-only sandbox and Claude Code in print mode with built-in tools disabled. Replies are text. The editor accepts up to 24 unique complete-line replacements across main.cpp, countdown.hpp, simulation.hpp and render.hpp in samples/switchyard. Build scripts, tests and Studio source are outside the automated edit list. Use Agent desk for broader tasks.

A local worktree isolates source changes. Compiling and running generated C++ uses your Windows account permissions and can affect files outside that worktree. Only start live work for trusted projects. The reviewer receives source, diff and test evidence. Studio executes the checks. A pass still needs your playtest and explicit local acceptance. No automatic push or merge is performed.

The correction budget ranges from zero to five, with three by default. An invalid edit, failed compile or test, change request or director correction uses an attempt. Unclear verdicts stop the run. Limit detection uses client messages. Continue can switch the author once before any successful edit. Once there is a candidate, the original independent reviewer must be available. Pause always waits. Use Resume after the limit resets.

Role options include either fixed pair, alternation after local acceptance, or a simple accepted track record. The last option counts accepted missions in two categories, visual and gameplay, giving more weight to fewer corrections. Ties use alternation. It starts with no prior history.

New Git task is for the manual Agent desk workflow. Mission Control creates its own task automatically. Only acceptance updates the next mission's starting revision. Restore good revision in the manual workspace uses the most recent passing comparison, which may be different. The bundled game keeps its original build.

## Agent desk

The first 0.2 preview adds a local SQLite index, saved task notes and author/reviewer handoffs. It treats a different task checkout as a separate project. The packaged source and live Git tasks have distinct indexes.

1. Extract everything into a fresh, writable folder. Launch DAEDALUS.exe and run a comparison with F6.
2. Open **Agent desk**. Search for **gate duration**, **frameClock** or **World**. The search ranks literal matches in project paths and lines. It does not perform semantic analysis.
3. Enter a goal and choose **Author**. Refresh the brief. Inspect the excerpts, measured gate timings, revision and tests. **Copy brief** copies the refreshed text to the clipboard. Agent desk sends nothing automatically.
4. Put the first developer's findings into **Findings to pass on**. Select **Independent reviewer**. Copy that brief to a separate session for independent verification. Review instructions are advisory. Use the client's own permissions for read-only operation.
5. Choose **Save and close** and reopen the desk. Goals, notes, search and role persist per workspace. Search and refresh also save. Escape discards unsaved changes. A new Git task begins with a new draft.

### Optional interactive clients

No model account or developer tools are required for the bundled search and replay. For live development install Git for Windows and choose **New Git task** first. Studio can open a native codex.exe or claude.exe found on PATH in that worktree. It displays the path and asks before launching. Check the account, model, billing route, permissions and prompt before you submit. Clients and usage are separate from Studio. The launcher checks common conflicting API settings, but cannot verify subscription coverage or prevent provider charges. No tokens are collected.

If you normally use an IDE, a command shim or a different terminal, use **Open task folder**, open your normal tool in that checkout and paste the brief there. An unavailable client leaves local search and copy usable. Manual Agent desk sessions use clipboard handoffs.

### Storage and verification

Agent notes, source excerpts and the cached index stay in local/desk under the extracted folder. Avoid entering secrets. Clipboard history may retain copied text. The bundled snapshot is intended for reading. Use a Git task for edits. A changed revision or tracked working edit invalidates selected evidence. Commit, build the task and run the comparison again when needed. The index scans selected source formats up to 500 files, 1 MiB per text file and 50,000 nonblank lines. A Windows 10/11 x64 system with the Windows SQLite runtime is expected. On Linux install the sqlite3 runtime library for tests.

## Build and test

Clone this repository with Git. The Windows desktop build uses Git metadata to identify the exact source revision. Use CMake 3.20 or newer and a C++20 compiler. On Windows, run the commands from an x64 developer shell with the Windows SDK and Git on PATH.

```sh
git clone --branch studio/0.3 https://github.com/Khannathan/DAEDALUS.git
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
