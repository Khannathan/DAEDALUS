# Spatial tools and AI experiments · 0.5.4

An AI developer can try an assembly on a private copy, run many measurements and discard the design before committing to a proposal. A second agent can test the proposed scene independently. The director controls locks, acceptance and recovery. Neither a measurement nor an offline comparison approves an edit.

## Check a previous scene

Open a saved scene with F9. Choose **Spatial → Check continuity**. The check uses the current pose, writes a copy to a new folder under Director → History, reloads it, checks the lock records, tries a temporary edit and verifies undo, redo and undo again. It reads back a restored scene and compares two Vulkan frames byte for byte on this device. It leaves the editor and source file alone. At full capacity the temporary edit toggles the reference grid.

A pass checks the current build against its own reload. Comparing to a previous release also requires a saved reference frame, identical camera and time, resolution and renderer. Keep previous releases and original scenes. Use Save copy for work you wish to retain.

## Measure first

F7 pauses playback. In the editor, choose an operation, edit its space-separated arguments and click Measure or Apply. The selected primary ID appears at the top. All measurements use world metres, Y up and the current pose. Look up IDs in the inspector. A survey tests visible scene meshes, excluding the procedural water, sky and overlays. A pose can hide a future collision with a moving part.

| Measurement | What to read |
| --- | --- |
| Distance and alignment | World pivot distance, signed XYZ offsets, bounds gap and signed interval gaps. Negative gaps indicate overlapping intervals. |
| World bounds | Exact world axis-aligned bounds from transformed vertices, including visible descendants. |
| Ray cast | First two-sided triangle hit along a segment. A null blocker means no hit before the endpoint. |
| Sightline | Ray toward the target bounds centre, excluding its whole subtree. A clear line to the centre gives no guarantee about the full silhouette. |
| Sightline grid | One row per Z, increasing X by the supplied step within each row. 1 means clear. The report counts first blockers by ID. |
| Clear width | Cast both ways from an open point at one height. Capped sides had no hit within the search radius. |
| Passage clearance | Repeat width samples along the other horizontal axis at several heights. Report the smallest sampled width, position, blockers and number of capped samples. |
| Scene audit | Count visible mesh bounds overlapping by over 1 mm on every axis. List the first 256 pairs. Flag objects above the water with no neighbouring box within 3 cm. |

Start width probes in open space. Inside solid geometry a ray can hit an exit face. Capped samples give lower bounds. A box can overlap empty space inside a ring. Isolated objects can be intentionally suspended. Use these results for investigation and confirm with close-ups. Physical walkability requires separate collision and movement tests.

**Quay exercise.** Use Passage clearance with the default arguments, 0 0.24 -3 x 5 0.1 31 0.16 7. This scans 31 stations from Z = -3 to 0 at seven heights. On the original example, the narrowest sample is about 3.12 m. On a modified scene, inspect the two hit IDs and the reported point. For two platform views use Sightline with -8 3.97 -1.5 sun and 8 3.97 -1.5 sun. These suggested observation points assume a 2.37 m deck and a 1.60 m eye height. For a broader test see Promenade.dquery. Its revision guard applies to the stock scene. To test your own version, make a copy of the query and substitute the revision reported by Check continuity after inspecting the scene.

## Build from a selection

The first independent root is the alignment reference. Selecting a parent and child processes the parent once. Construction applies in one undo step. New copies are selected. Use a fresh prefix for every operation.

| Command | Effect |
| --- | --- |
| selection.linear row 4 0 0 -2.5 | Make four additional copies 2.5 m apart along negative Z. |
| selection.radial arc 5 y 0 0 0 60 | Rotate five new copies about world Y through the origin. Include the source for six positions. |
| selection.mirror east x 0 | Reflect layout across X = 0. Preserve positive mesh handedness by reversing the local X basis. Asymmetric mesh vertices are unchanged. |
| selection.copy pair 2 0 0 | Duplicate entire selected trees with a world offset. |
| selection.align y min | Match bottom bounds to the first root. Use center or max for other edges. |
| selection.distribute x | Space three or more centres evenly, keeping outer centres fixed. |
| selection.surface deck 0.02 | Drop the bounds bottom to 2 cm above the first target triangle under its centre. Start above an independent target. |

Array IDs use prefix.1, prefix.2 and so on. Multiple selected roots use prefix.1.1 and prefix.1.2 within the first step. Descendants append a dot and their original ID. Invalid IDs, collisions, nonrepresentable transforms, lock violations and capacity errors reject the transaction. See Starfall.dpatch for a complete radial array, linear array and mirrored tree. The example adds 92 entities to the 94-entity Quay.

## Survey protocol

A DQUERY works on the required revision. After the header and guard, the author may include up to 256 permitted entity or selection edits before the first probe. Reviewers can measure only the candidate. Include 1–64 probes and finish with scene.end. The maximum is 1,024 rays per survey with an 80 million triangle test limit for the probes. Split expensive grids into smaller requests. See the [command catalog](../contracts/scene.json).

    DQUERY 1
    scene.require eadfe397589b19ef
    entity.select w0.lens
    selection.linear trial 3 0 0.5 -2
    probe.bounds trial.3
    probe.sight 0 2 5 sun
    probe.grid sun -8 2 1 0.5 0.25 33 30
    scene.end

The author receives results and must restate every desired edit in the final DPATCH. Each trial starts from the original. Private means isolated from the working scene. Live trial records stay in mission history and results go back to the requesting client. Each role gets two survey attempts across all rounds, including invalid attempts. They can consume up to four additional client calls. The local CLI can run separate experiments without a mission or provider account.

## Offline interface

Run these in PowerShell from the extracted folder. Give each output an unused name. All commands below work without AI clients. The CPU survey needs no Vulkan device. Compare requires a guarded scene-only patch and produces no acceptance decision.

    $scene = '.\examples\Lantern-Quay.dscene'
    .\Viewport.exe --survey $scene .\examples\Sightlines.dquery .\Scan01 | Out-Null
    Get-Content .\Scan01\survey.json
    .\Viewport.exe --survey $scene .\Audit01 | Out-Null
    .\Viewport.exe --profile $scene .\Timing01 | Out-Null
    .\Viewport.exe --compare $scene .\examples\Starfall.dpatch .\Pair01 | Out-Null
    .\Viewport.exe --continuity $scene .\Check01 | Out-Null

Compare writes comparison.json, changes.txt and comparison.txt. Inside proposed, compare original-matched.bmp with views.bmp. The tiles show the saved camera, overview and two detail or alternate views, in reading order. Automated framing prioritizes changed assemblies and uses bounded camera positions. Inspect the saved camera-1 through camera-4 view files when an object is off screen.

In the interactive comparison, F7 switches between groups and components and filters additions, edits or removals. Double-click a visible item to frame it. Removed items use the original side. F6 switches sides with the camera fixed. Esc restores the editor.

## Image delivery and performance

The live Windows panel supplies four-view PNGs through Codex image arguments or a Claude Code stream request. Only the client result is used for review. Each image sheet carries a random five-digit label outside the text prompt. A matching reply line beginning with # SEEN confirms that the labels were returned. This is evidence of image access. It cannot establish visual review quality. An unconfirmed receipt leaves the status explicit, and does not block a text verdict. Check attachments.txt, delivery.txt and the reply in each call folder. A failed transport can leave only the preparation record. Choose Text only before Resume if image input is unavailable. Check subscription usage before retrying.

Offscreen evidence uses two warm-up frames and nine synchronized 800 × 450 captures. Read timings.csv and performance.txt. The render phase includes CPU submission and a queue wait. Readback includes the second submission, wait, map and CPU copy. File encoding is excluded. The p95 of nine samples is the slowest. These times are diagnostics for offscreen work. The viewport footer reports actual presentation rate, median and p95 frame intervals after a sustained orbit, pan or transform. Compare like resolutions and scene poses on the same machine.
