# Scene Director · 0.5.4 preview

Scene Director works on the scene open in Meridian. It has its own mission folders and uses no Switchyard project. Older saved scenes open directly. Keep earlier installations and original files. Use **Save copy** for a new version.

## First check without a subscription

1. Launch **Viewport.exe** from the extracted folder. Use **F9** to open **examples/Lantern-Quay.dscene**. Expect 94 entities.
2. Choose **Director** or press **F8**. Select **Rehearse**. This runs a built-in two-signal proposal, renders both scenes and simulates review. It never starts either client.
3. Wait for **Rehearsal complete**. The activity should show 94 original entities, 100 proposed, six additions and zero modifications or removals. **Accept locally** stays disabled.
4. Choose **Proposed**. Hide the floating panel with **F8** for an unobstructed view. Look for a new floating crystal and ring on each outer side. Orbit, pan or zoom. Switch with **F6** to check the same view of the original. Turn on **Highlights** for mint additions, amber property edits and red removals on the original. Boxes cover visible bounds, including descendants for a group. Press **F7** for **Changes**. Switch from assemblies to components to see all six additions. Double-click a visible result to focus it. The changes file lists every changed record, including hidden ones.
5. **Esc** or **Editor** leaves comparison. Reopen the panel, choose **Reject**, then **New**. Verify the editor still has 94 entities. The rehearsal stays in **History**.

## Live workflow

The Windows preview looks for native codex.exe and claude.exe on PATH. Sign in through the official clients first. Check the executable paths in the confirmation. The editor checks for ChatGPT and Claude.ai sign-ins and blocks common API environment overrides. Your clients, account settings, hooks and billing policies still apply. Review settings before starting. Keep secrets out of scenes, names, objectives and feedback.

- Select a primary entity before starting. **Lock object** protects its record and its ancestor records. **Lock tree** also freezes its subtree and prevents new children or reparenting inside it. Direct locks appear as [L] or [T] in the hierarchy. **Unlock** removes the primary entity's own lock. A parent tree lock can still apply. Lock changes participate in undo. Save a copy to retain them across sessions.
- A human can still edit the scene. Locks constrain the final state of loaded patches and agent proposals. They do not prevent new geometry elsewhere from overlapping a protected object. Check sightlines in comparison. Adding locks changes the revision. Apply old guarded patches to their original unlocked bases.
- Enter one objective. For a first live trial on Lantern Quay, protect the altar tree and ask for two small mint lanterns on separate new posts flanking the promenade, without moving existing objects. Default roles are Codex author and Claude Code reviewer. Swap them before starting if desired. Choose zero to five corrections. Three is the default.
- **Start live** sends scene data through installed clients. Both receive the objective, hierarchy, camera, mesh bounds, world bounds, capacity, locks and editing instructions. The reviewer also gets the patch, changes, candidate bounds, capture difference and timing. With **Images on**, both clients are offered PNG evidence. Claude Code runs with tools disabled. The first author call receives four original views. Reviewers and subsequent revisions with a validated proposal receive two matched sheets. Check the image label status for each call. Click **Images on** to select **Text only** before starting or resuming. There is no automatic retry on transport failure. Codex runs in a read-only sandbox. Treat local client configuration as trusted. The web chat has no connection to this process.
- Either role may request two [surveys](SPATIAL.md) over the whole mission. This can add four client calls beyond the normal rounds. Survey attempts use no correction slots. The author returns a DPATCH against the original revision. The editor validates commands and protection on a copy, verifies save and reload, and renders at a matching pose. Only a separate reviewer verdict ending in a single PASS line unlocks a live decision. Invalid edits, requests for changes, unclear reviews and **Revise** consume the shared correction budget. Each attempt starts from the same original. A blocked mission can be rejected.
- **Pause** takes effect at a checkpoint. A provider call already running may finish and count toward usage. **Resume** continues or retries the interrupted stage. **Cancel** stops a supervised client and leaves the editor alone. Local GPU work can finish before cancellation takes effect. Close the panel or use **F8** to hide it while work continues. Closing the application ends the mission. Earlier evidence survives, but resuming a running mission requires the same session.
- **Original** and **Proposed** share a separate comparison camera and frozen time. The evidence uses 800 × 450 captures, two warm-up renders and nine samples reporting median and p95 times for rendering and readback separately. These numbers depend on load and cannot predict interactive FPS. Large scenes can exceed a client's context window even when they fit the engine. The 2,048-entity limit is independent of triangle count.
- To request another round after a pass, type feedback beside **Revise** and click it. **Reject** preserves the current editor. **Accept locally** requires confirmation, checks for stale edits and revalidates the in-memory patch. It saves and reads back both recovery scenes before applying one undoable edit. The current editor camera is retained. Authored scene changes or different locks block acceptance. Start a fresh mission after deliberate edits. Comparison navigation leaves the editor undo stack alone.

## History and recovery

**Files** opens the current mission. **History** opens %LOCALAPPDATA%\DAEDALUS\SceneMissions\local. Folders use UTC timestamps. They contain base.dscene, objective.txt, mission.json, activity.log, captures, per-attempt patches, validation details, live prompts, replies, diagnostics and the decision when made. A process crash can leave an incomplete folder. Treat this material as private. No automatic cleanup runs.

Acceptance creates a recovery folder with **before.dscene** and **accepted.dscene**. Open either with **F9**. The source file stays intact. Use **Ctrl+Z** immediately after application for undo, or **Ctrl+S** to keep a named copy. Copy important scenes to a separate drive for protection against disk failure.

## Structured interface

See [scene.json](../contracts/scene.json). A saved scene can include one scene.protect ID object or scene.protect ID tree record per protected root. A patch cannot set permissions. The author response must start with DPATCH 1 and scene.require REVISION, contain at most 1,024 entity or selection edits, and end with scene.end. Picking, framing and camera changes are excluded. The response is parsed as data. The editor never executes an author response as a shell command.

For a local rehearsal in PowerShell, use an unused output directory. This path makes no provider calls and writes no acceptance decision.

    .\Viewport.exe --rehearse .\examples\Lantern-Quay.dscene .\Trial-001 | Out-Null
    Get-Content .\Trial-001\activity.log

Use --validate, --check, --apply and --run for individual operations. The GUI retains exclusive control of live dispatch and approval. The public test suite uses simulated clients. Windows interaction, installed CLI versions, live account routing and artistic quality require a local trial.
