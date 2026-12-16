# Meridian scenes · 0.5.3

See [visual editing](VISUAL.md) for selection sets, handles, snapping and bounds.

A scene file defines the editable objects, hierarchy, appearance, selection, camera and animation time. Mesh names refer to procedural geometry built into Studio. The sky, water and the global lighting model belong to the renderer. The JSON [command catalog](../contracts/scene.json) lists the available components, exact arguments and limits. Camera operations use the [viewport protocol](COMMANDS.md).

## Try the editor

Launch Viewport.exe, choose **Open** or press F9, then choose examples/Twin-Horizons.dscene. The file opens paused. The amber observatory on the left is West / Ember. The mint observatory is East / Tide. Press Space to see their instruments rotate at different speeds. Use the wheel over the hierarchy to scroll and the wheel over the scene to zoom.

- Choose a row to inspect it. The plus or minus beside a parent folds or expands it. The right-hand ON or OFF control toggles local visibility. Three dashes mean a parent is hidden. F4 toggles the panel.
- Select West / Ember and press H. Its entire assembly disappears. Ctrl+Z brings it back. Ctrl+Y redoes the change. The camera, object edits and file loads share one 128-step history. The playback clock does not create entries.
- Choose **Edit** or press Enter. Change Lamps to violet or Rotation Y to 35, then Apply. The whole dialog is one undo step. Position is in metres, rotation in degrees, and scale is relative to the parent. Use **Frame** or F to aim at a pivot within camera range.
- **+ Add** starts a cube under the current selection. Choose Scene root in the parent list for a new top-level object. A group has no geometry. Use a group to move several objects together. A name can change while its ID remains stable.
- **Duplicate** or Ctrl+D copies the selected subtree and offsets the copy along the parent's X axis. Delete asks before removing the selected object and all descendants. Reparenting preserves local values and may move an object in world space.
- **Save copy** or Ctrl+S writes a new .dscene file. Pick an unused name. The default folder is %LOCALAPPDATA%\DAEDALUS\Scenes. The title asterisk tracks authored entity changes. Selection, playback and camera changes alone do not trigger the exit warning. Save if you want to retain the exact view. Undo history and panel state last only for the session.
- **Capture** or F12 pauses and opens a new local folder with a frame, camera, scene, entity report and render report. Keep scene.dscene to reproduce scene edits. Opening view.dview alone only replaces camera, light, animation time and display settings. Existing .dview files still work.

To try an animated component, start with the original Meridian scene and load examples/Orbit-Study.dpatch. Press Space. Four lanterns follow their rotating parent. Undo once to remove the whole patch. To test a lighting correction, load examples/Amber-Ring.dpatch on Meridian.

## AI workflow

A local client can inspect and propose changes through the same command parser as the inspector. Run this PowerShell example from the extracted preview directory. Each command creates a fresh output directory. The inputs remain untouched.

```powershell
$review = Join-Path $env:TEMP ("Meridian-" + [guid]::NewGuid())
& .\Viewport.exe --validate .\examples\Meridian.dview $review | Out-Null
if ($LASTEXITCODE -ne 0) { throw "Inspection failed" }
$scene = Get-Content (Join-Path $review 'entities.json') -Raw | ConvertFrom-Json
$scene.entities | Select-Object id, parent, mesh, lamps
$patch = Join-Path $review 'candidate.dpatch'
@(
    'DPATCH 1'
    "scene.require $($scene.revision)"
    'entity.clone observatory west'
    'entity.position west -15 0 -2'
    'entity.rotation west 0 25 0'
    'entity.lamps west amber'
    'entity.spin west -0.65'
    'camera.target -7 3 0'
    'camera.set -8 9 32 42'
    'scene.end'
) | Set-Content -Path $patch -Encoding ASCII
$out = Join-Path $review 'candidate'
& .\Viewport.exe --apply (Join-Path $review 'scene.dscene') $patch $out 1600 900 | Out-Null
if ($LASTEXITCODE -ne 0) { throw "Read result.json in the candidate folder" }
Invoke-Item (Join-Path $out 'frame.bmp')
```

Inspect the candidate frame and load its scene.dscene with F9. Alternatively, load the patch directly against the same original scene in Studio. The revision guard checks the authored hierarchy before any edit. It excludes the camera, selection and animation clock. It is a change detector, not a signature. Use the saved scene when exchanging work across different machines. The built-in procedural scene may have slightly different floating-point coordinates on other compilers.

Use --check instead of --apply to test a patch without rendering. Use --run instead of --validate to render a scene or camera. The runner exits 0 on success and 1 on error. If it created the output folder, inspect result.json for errors. No renderer command launches an AI client or approves changes. The [Scene Director guide](DIRECTOR.md) describes the live workflow and local rehearsal.

## Scene rules

- Scene and patch files allow 2 MiB, 10,000 commands and 768 bytes per command. Live proposals have smaller limits in the catalog. Scene protection records affect the revision. Older builds cannot read these records.

- DSCENE 1 begins with scene.empty or scene.meridian. DPATCH 1 uses the current scene. Both require scene.end. The caller must create parents before children. Lines are processed in order on an isolated copy. Any invalid operation rejects the entire batch. A patch can undo or redo its own last 128 changed states. It cannot access prior editor history.
- Local axes use Y up. Scale is applied before X, Y and Z rotation, followed by translation. The parent transform then applies to the child. The world basis vectors in entities.json are the transformed X, Y and Z axes. Spin multiplies the instrument's built-in rotor and dial animations. It propagates to descendants. Zero freezes the built-in rotation. A negative value reverses it.
- A nonzero entity.turn attaches a Y-axis turntable to any entity. This adds degrees per second times scene time to local Y rotation. Zero detaches it. Lamp color overrides emissive accents. Inherit uses the parent setting. Original restores the mesh palette. Off dims the accents. These settings do not add point lights.
- entity.clone copies descendants using the new root ID, a period and each source descendant ID. A collision or an ID over 64 characters rejects the clone. The command keeps the same local coordinates until moved. entity.remove deletes a whole subtree. entity.parent changes only the parent reference.
- Entity IDs are unique within the scene. Names are quoted printable ASCII. Built-in geometry, 2,048 entities and 24 hierarchy levels are the preview limits. Validation also bounds the products of ancestor scales to 0.001–100, total reach to 500 m and the combined spin multiplier to ±64. See contracts/scene.json for individual field limits.
- Rendering compares best at the same resolution and device. The default camera may crop distant objects in narrow windows. Toggle the sidebar or zoom out to widen the composition. The current fixed shadow map covers the central region.
