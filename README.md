# DAEDALUS Studio 0.5.4 Preview

## Spatial intelligence

Every major editor capability should eventually be available through a structured interface. **Give AI developers room to go further.** Build tools around what an agent can measure, generate and verify at scale, even when there is no practical equivalent in a human workflow. The director sets the objective, protects work and decides what to keep.

**Start offline.** Extract the ZIP to its own folder. Launch **Viewport.exe** and press **F9** to open **examples/Lantern-Quay.dscene**. Press **F7** and choose **Check continuity**. Expect PASS, 94 entities and a matching frame. Close the dialog. Press **F9** again and open **examples/Starfall.dpatch**. Look for a crown of sixteen sunstones, two rows of guide lights and 186 entities. One **Ctrl+Z** should restore the original 94.

**Spatial** opens measurements and construction. During a comparison, **Changes** opens a filterable list of assemblies and parts. Both use **F7**. The [spatial guide](engine/SPATIAL.md) covers private trials, image checks, clearance scans and offline comparisons. In the Windows ZIP the guide is under source/engine.

## AI Scene Development

**Rehearsal** — Extract the whole ZIP into a new folder. Keep your previous installation and original scenes. Launch **Viewport.exe** directly. Press **F9**, open **examples/Lantern-Quay.dscene**, then choose **Director → Rehearse**. This local check needs a Vulkan driver and makes zero AI calls. Leave Switchyard closed.

Look for **Rehearsal complete**, six additions, zero modifications and zero removals. Choose **Proposed** and use **F6** to switch between 94 and 100 entities. **F8** hides or restores the panel. Approval stays disabled during rehearsal.

Read [Scene Director](engine/DIRECTOR.md) before using **Start live**. In the archive the guide is under source/engine. Live missions use your installed Codex and Claude Code clients, can consume usage allowances and send scene data to both providers. Decide locally after independent review. The editor keeps recovery copies outside the installation.

## Visual Scene Editor

Extract the whole archive to a new folder and launch **Viewport.exe** directly. The editor needs a Vulkan-capable Windows x64 driver. It runs without opening a Switchyard project or connecting an AI account. Keep your earlier installations and save edited scenes under fresh names.

1. Press **F9** and open **examples/Lantern-Quay.dscene**. Look for 94 entities and the bridge facing the large Sun crystal.
2. Click the nearest left crystal. The inspector should show **w0.lens**. Press **W** and drag the green arrow up. Press **Ctrl+Z** once to put it back.
3. Shift-click the matching crystal on the right. Both should have corner marks. Turn on **Snap** with **S**, then move the pair. Press **Escape** during the drag to cancel. Use **E** to rotate the pair, or **R** and drag the white center up to enlarge it.
4. Reopen the original example after saving any changes you want to keep. Open **examples/High-Tide.dpatch** via F9. Expect 120 entities at sunset. One undo should restore the 94-entity scene. The patch checks the starting revision.
5. Use **Ctrl+N** for a blank scene with a visible grid. Choose **+ Add**, select a shape and apply. Use the Scene root parent when adding independent objects. **Ctrl+S** saves a new copy.

See the [visual editing guide](engine/VISUAL.md) and [command catalog](contracts/scene.json). In the Windows ZIP, these files are under source. F12 writes a clean frame without editing handles, the scene and camera, and the entities, spatial and render reports. The previous scene and view formats still open. A saved multi-selection uses commands introduced in 0.5.2. Locks and scenes over 256 entities require 0.5.3 or later.

## Try the Meridian scene editor

1. Extract the entire ZIP to a separate folder. Start **Viewport.exe** directly or choose **Vulkan viewport** in the Project library. Leave Switchyard closed. This preview requires a Vulkan-capable Windows x64 driver. It needs no SDK or AI sign-in to run.
2. Press **F9** and open **examples/Twin-Horizons.dscene**. Look for two observatories and a hierarchy with 31 entities. The amber one on the left is selected. Press **Space** to play the animation.
3. Press **H** to hide the selected assembly and **Ctrl+Z** to restore it. Choose **Edit** to change position, rotation, scale, parent or lighting. **Save copy** writes a new scene. Choose an unused name. **F4** toggles the inspector.
4. Press **F12** to capture a frame, view, scene and three JSON reports. In the ZIP, see source/engine/SCENES.md for the complete exercise and command examples. See source/contracts/scene.json for the AI command catalog.

Left drag orbits, right drag pans and scroll zooms over the canvas. Keys 1–4 change cameras. L cycles lighting, M cycles shading, G toggles the grid and Home resets the view. F9 accepts existing .dview files, complete .dscene files and .dpatch edit batches. The [scene guide](engine/SCENES.md) covers persistence and undo.

The interactive editor runs on Windows. Linux supports command-line validation and rendering. Scenes are standalone local files. Switchyard continues to use its existing renderer and project backups. Use Scene Director in the viewport for scene missions.

## Development principle

For each new feature, document the commands, inputs, evidence and permissions. Share validation between editor and automation, provide undo for edits and test equivalent outcomes. Also ask what becomes possible if an agent can run a thousand measurements, try alternatives on disposable scenes or challenge another agent’s conclusion. Design those operations directly. Keep approval, recovery and publishing under the director’s control.

## If you already have a 0.4 project

1. Close the previous Studio and active tasks. Keep your previous installation. Extract this entire ZIP into a separate folder such as `C:\DAEDALUS\Studio-0.5.4`. Launch DAEDALUS.exe as your regular user.
2. Choose your existing project from the library. If necessary, use **Locate** and select its folder containing project.dls. If asked to launch a preferred older Studio version, choose **No** to stay in 0.5.4. Confirm the accepted ID and approve rebuilding your trusted project. Studio takes a protected snapshot before switching builds. The game source stays at its accepted commit.
3. Choose **Run QA** in Studio. This builds the accepted game in a fresh task, runs the project's CTest suite and both replays, and builds a separate HUD probe using the new Studio files. It runs locally without an AI session. The active game and current development task remain selected. Allow space for the build and temporary captures.
4. The **Quality report** opens after capture. Choose **Final second**, then **Reverse**. Expect the warning at 120 ticks and no warning after crossing and reversing. Toggle **Follow** and **Overview**. **Open PNG** opens a full-size image. **Report folder** opens all 22 frames, details, and test rules. Scroll the text panel for measurements. **QA report** on the main window opens the latest completed capture, which can be a mission candidate. Check its revision.
5. A fault fixture observation at zero ticks is informational. This intentionally bad clock stays open too long at 30 FPS. An older game may still show its warning then. On the normal clock both the warning and bar must clear at closure. Older projects that never had a closing warning report the reduced coverage.
6. For a local end-to-end demonstration use **Mission Control** and **Rehearse** on a test project. If a completed mission is open, **New objective** returns to the form. The scripted edit adds REHEARSAL and proposes a check for that label. Open **QA report** in Mission Control, then toggle **Accepted** and **Tested** on the same frame. A successful demonstration shows FAIL -> PASS for the new label. Rehearsals cannot be accepted.

## What the report measures

The harness compiles the selected Switchyard source independently of the project build scripts. On Windows it calls the game's draw function and key handler with an offscreen GDI surface. It records 1280 by 720 PNGs for 11 states in two views. The comparison counts RGB pixel changes against a fresh capture of the approved source on the same machine. Intended changes need visual review. Drawing and readback times and peak process memory are diagnostics. They do not measure live input responsiveness, steady-state game FPS or GPU memory.

The fixed checks exercise every remaining tick at 30, 60 and 120 simulated FPS. They also check the gate, HUD bar width and color, amber warning, reversal, reactivation, both reset paths, pause redraw and resume key. Test scenes use controlled starting positions. Live pause timing, readability and visual intent still need a human check. The Linux test adapter records text calls and exercises the game renderer and HUD rectangles. Only Windows rasterizes the actual Win32 text.

For new AI missions, the author supplies one to six declarative CHECK lines before the edits. For example, `CHECK reverse warning 0` or `CHECK closed text Return to the plate`. Studio accepts a limited set of fields and states in qa/spec.hpp. The client has no edit command for the test harness or existing tests. Studio runs proposals on both versions, sends textual evidence to the other reviewer and keeps the PNGs local. A newly passing check receives FAIL -> PASS. A check that already passed receives Coverage only. A failing check returns to the author within the correction budget. An unrelated passing check still needs reviewer judgment.

Acceptance records the proposed checks for later missions in that project. Even exact text becomes a protected requirement, so review it before accepting. Edited evidence or a changed approval blocks acceptance. This preview does not have a test retirement UI. Complete old pending reviews in the original installation or request a fresh correction. Backups include local QA evidence and mission checks. A Git-only publication omits these local records.

If a build or probe stops before the report is ready, inspect the latest local/verification or local/missions logs and local/builds probe logs. A previously completed report may still be available. Only run trusted native code. Process supervision and restricted edit paths do not isolate C++ from your Windows account.

## New projects and 0.3 imports

The Project library keeps Switchyard projects, Git tasks, mission history, evidence and verified backups outside the Studio installation. Use a separate directory for each Studio version. Import and restore work locally without starting an AI session or publishing to GitHub.

## First run on Windows x64

1. Keep your existing installation intact. Close Studio, Switchyard, Git operations and any clients editing your project. Make a private safety copy of the entire old folder on another drive if possible. The old Git tasks can point back to the original folder.
2. Extract the entire new ZIP to a separate short path such as `C:\DAEDALUS\Studio-0.5.4`. Use Git for Windows with relative worktree support (2.56.1 recommended). The included Smoke-Test.cmd exercises a disposable project and checks the sample. Run DAEDALUS.exe as your regular user.
3. For a 0.3 project, choose **Import 0.3 project**. Select the extracted 0.3 folder containing DAEDALUS.exe and local. Choose a new project name under `C:\DAEDALUS\Projects` or another writable local folder. Check the full accepted revision and destination in the preview. Cancel if the revision differs from your acceptance record. Allow room for the backup, working copy and a fresh build.
4. Confirm the import. Studio saves a protected snapshot, checks file hashes, reconnects the copied Git tasks and validates their repository. The library shows the accepted revision separately from the Studio version. Choose **Open project** and approve the rebuild of trusted source. Studio builds the accepted game in a fresh task, runs that revision's tests and compares replays. The game retains its existing source revision when the Studio host changes.
5. Press **F5**, check your accepted changes and close the game with Escape. Check your mission feedback, task files and previous runs. Click **Projects**, select the protected import snapshot and choose **Restore copy**. Give it a different name. Open the recovery copy, confirm the same revision, rebuild and play it. Use **New Git task** in the recovery copy to check that its new task starts at the accepted commit. Return to the original imported project for development.
6. Keep 0.3 available until you have checked both copies and saved a verified backup off the project drive. If a check fails, retain the old folder and the error message. Rebuild logs are in the new project's local/verification. A damaged or missing accepted revision requires recovery from a known good backup.

For a fresh sample, choose **New project**. This creates an independent Switchyard project from the bundled source. It has no previous local edits. **Locate** opens the folder containing an existing project.dls.

## Backup and recovery

- **Back up now** captures local/ including the Git object store, branches, task indexes, uncommitted changes, ignored files, builds, prompts and evidence. Keep private data out of public uploads. Backups are unencrypted. Close external writers before copying. The preview accepts ordinary local files and complete repositories. It rejects links, junctions and unsupported repository layouts. External assets and files outside local/ need their own backup.
- **Settings** defaults to daily while Studio is active or on the next project open. Choose every four hours, daily, weekly or only after acceptance. Studio backs up after local acceptance and before switching Studio builds. It does not install a background service. An interrupted acceptance is checked on reopening. If backup fails after acceptance, free space and reopen to retry.
- The default budget is 12 copies and 10 GiB. The latest and **protected** copies survive both limits. A warning can mean these copies alone exceed the budget. The import and pre-upgrade snapshots start protected.
- **Show folder** opens the selected backup. Copy the entire save- folder, including files, manifest and seal, to another drive. Use **Restore from folder** to select that folder. Each restore produces a new project ID in a new folder. Check its settings, including GitHub and preferred Studio, before continuing. Never run a backup from an untrusted source. SHA-256 checks identify corruption but do not authenticate the author.
- Set a preferred compatible 0.4 or 0.5 installation per project. Studio can offer to launch that version when available. An installation is separate from the game source. Upgrading game code or merging branches remains a manual development task.
- The default GitHub policy is **Manual**. **Local only** disables publishing in Studio. **Ask after acceptance** offers a separate confirmation. Publishing sends the accepted commit and its Git ancestry to a project-specific branch in the configured repository. Review all tracked content and history first. A Git push cannot replace the private project backup.

## Mission Control

Mission Control runs one Switchyard objective through development, testing, independent review and a local decision. The Agent desk remains available for manual work.

1. Open a project. For a rehearsal, use a fresh test project so your current mission stays selected in the working project.
2. Select Mission Control, then Rehearse. A scripted edit adds a REHEARSAL label to a disposable Git task. Git, CMake, CTest and replay processing run locally. No client is contacted. The review verdict is simulated. Select Playtest to see the label, then Escape to exit the game. Accept locally is disabled for rehearsals.
3. Select New objective. Enter a small Switchyard objective that is still needed in this project. Choose developer roles, a correction limit and a usage-limit policy. Start mission opens a confirmation with the local client paths.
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

Agent desk includes a local SQLite index, saved task notes and author/reviewer handoffs. It treats a different task checkout as a separate project. The packaged source and live Git tasks have distinct indexes.

1. Open a project and run a comparison with F6.
2. Open **Agent desk**. Search for **gate duration**, **frameClock** or **World**. The search ranks literal matches in project paths and lines. It does not perform semantic analysis.
3. Enter a goal and choose **Author**. Refresh the brief. Inspect the excerpts, measured gate timings, revision and tests. **Copy brief** copies the refreshed text to the clipboard. Agent desk sends nothing automatically.
4. Put the first developer's findings into **Findings to pass on**. Select **Independent reviewer**. Copy that brief to a separate session for independent verification. Review instructions are advisory. Use the client's own permissions for read-only operation.
5. Choose **Save and close** and reopen the desk. Goals, notes, search and role persist per workspace. Search and refresh also save. Escape discards unsaved changes. A new Git task begins with a new draft.

### Optional interactive clients

No model account or developer tools are required for the bundled search and replay. For live development install Git for Windows and choose **New Git task** first. Studio can open a native codex.exe or claude.exe found on PATH in that worktree. It displays the path and asks before launching. Check the account, model, billing route, permissions and prompt before you submit. Clients and usage are separate from Studio. The launcher checks common conflicting API settings, but cannot verify subscription coverage or prevent provider charges. No tokens are collected.

If you normally use an IDE, a command shim or a different terminal, use **Open task folder**, open your normal tool in that checkout and paste the brief there. An unavailable client leaves local search and copy usable. Manual Agent desk sessions use clipboard handoffs.

### Storage and verification

Agent notes, source excerpts and the cached index stay in local/desk under the project folder. Avoid entering secrets. Clipboard history may retain copied text. The bundled snapshot is intended for reading. Use a Git task for edits. A changed revision or tracked working edit invalidates selected evidence. Commit, build the task and run the comparison again when needed. The index scans selected source formats up to 500 files, 1 MiB per text file and 50,000 nonblank lines. A Windows 10/11 x64 system with the Windows SQLite runtime is expected. On Linux install the sqlite3 runtime library, Git with relative worktree support and OpenSSL development headers for tests.

## Build and test

Clone this repository with Git. The Windows desktop build uses Git metadata to identify the exact source revision. Use CMake 3.20 or newer and a C++20 compiler. On Windows, run the commands from an x64 developer shell with the Windows SDK and Git on PATH.

```sh
git clone --branch studio/0.5.4 https://github.com/Khannathan/DAEDALUS.git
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

The 120 FPS reference run should miss the exit. The fixture/frame-clock branch deliberately makes that defect the default for the sample. Run the passing suite on studio/0.5.4.

For a standalone Linux comparison, run both targets from the project root.

```sh
./build/ClockFixture --replay build/route.txt build/before
./build/Switchyard --replay build/route.txt build/after
./build/EvidenceChecks build
```

Each replay emits a bitmap, a CSV event log and a table of frame rates, gate durations and exit ticks. The Studio comparison also saves a run manifest with SHA-256 checksums. Use `python tools/verify.py PATH_TO_RUN` to verify a complete Studio run.

## Local workspaces

Studio uses a local Git bundle to create task worktrees. Commit edits in a task before building it. Restore creates a fresh worktree at the last passing revision. Builds and executables use your normal account permissions, so only run trusted code. Keep generated bundles, local task folders and evidence outside version control.
