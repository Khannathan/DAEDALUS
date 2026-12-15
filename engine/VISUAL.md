# Visual editing in 0.5.2

## Controls

| Action | Mouse or keyboard |
| --- | --- |
| Select | Q then click a visible mesh. Shift-click toggles membership in the viewport or hierarchy. Click sky to clear. Select a group through the hierarchy. |
| Navigate | Left drag away from handles orbits. Right drag pans. Wheel zooms. F frames the primary object's pivot. Home resets the view. F4 hides the inspector and disables editing overlays for camera work. |
| Translate | W, then drag an arrow. Red is X, green is Y and blue is Z. Orbit slightly if an axis points straight at the camera. |
| Rotate | E, then drag along the tangent at the grabbed point of a ring. The color determines the axis. |
| Scale | R, then drag a colored square outward or inward. Drag the center square up or down to scale all axes together. |
| Coordinates | X toggles World and Local. Enter opens exact local values on the primary entity. |
| Snapping | S toggles increments of 0.5 m, 15 degrees or 10% of the original size. Align moves the selection pivot to the nearest 0.5 m world grid intersection. G shows or hides the reference grid. |
| History | Escape during a transform cancels it. Release commits one change. Ctrl+Z undoes and Ctrl+Y redoes. Navigation also uses history. |
| Edit a set | Ctrl+D copies selected subtrees and moves them 2 m along world X. Delete asks for confirmation. A selected parent carries all descendants once. |
| Files | Ctrl+N starts a blank scene. Ctrl+S saves under an unused filename. F9 opens a scene, view or patch. F12 creates a clean capture. |

Transform drags pause playback. Space resumes it. The hierarchy and numeric inspector refresh at release. The footer samples the amount while dragging. Completed changes and camera drags lasting at least 0.75 seconds display **Last edit**, **Last orbit** or **Last pan** for 15 seconds. Edit measurements start at handle press. Camera measurements start at the first camera change. Both include pauses until release and count successful or suboptimal presents. Compare at the same resolution and scene time. The ordinary FPS counter is separate.

## Shared scene operations

The viewport and structured commands use the same projection, mesh intersection, selection rules and transform math. For example, a client can use the following patch on the unmodified Lantern Quay example.

```text
DPATCH 1
scene.require eadfe397589b19ef
entity.select w0.lens
selection.add e0.lens
selection.move world y 0.99 0.5
scene.end
```

Check the revision in entities.json before editing. A revision covers the authored object hierarchy. For camera-dependent picking or animated parents, replay the captured scene and set the desired time explicitly. Start with entity.select to replace any existing selection. A patch runs on an isolated copy. One invalid operation rejects the whole proposal.

- selection.pick accepts viewport width, height, zero-based X and Y from the top left and replace or toggle. It intersects the nearest visible triangle at the pixel center, including animated lenses, dials and rotors. A miss clears the selection in replace mode. Use IDs for stable edits across different camera views.
- selection.move, selection.rotate and selection.scale accept space, axis, signed amount and snap step. A step of zero disables rounding. Scale is fractional change, so 0.2 means 1.2 times and -0.2 means 0.8 times. Only scale allows all as the axis. selection.grid takes a spacing in metres.
- Use selection.add or selection.toggle with an existing ID. selection.remove removes the selected subtrees. selection.copy takes a fresh ID prefix and a world displacement. For multiple roots the new IDs end in .1, .2 and so on, in root selection order. The selection follows the copies.
- The pivot is the mean world position of selected roots. If a parent and descendant are selected, only the parent participates. Local movement and rotation use the first selected root's transformed axis. Local axis scaling scales each root's matching local component and distributes the root pivots along the first root's axis. An operation requiring shear cannot be stored as position, rotation and scale. It is rejected. Try uniform scaling, local scaling or editing the parent.
- spatial.json reports the revision, ordered selection and world-axis-aligned bounds of each visible mesh including visible descendants at the captured time. Min and max are XYZ metres. Empty or hidden subtrees have null bounds. Bounds describe geometry before water clipping and occlusion. Editor brackets use a cheaper conservative box. They can be larger than the mesh.
- Scene files retain the selection. Selection alone does not change the authored revision or trigger a save warning. Existing 0.5.1 scene files remain readable. Deselect extra objects before saving a copy intended for 0.5.1.

The [scene guide](SCENES.md) covers the batch runner and limits. Run --check to validate a patch without GPU access. Use --apply to produce a frame. Neither operation changes the input file. Mission Control does not dispatch these scene commands automatically.
