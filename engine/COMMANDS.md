# Meridian viewport protocol · DVIEW 1

The desktop viewport and batch runner share the C++ Session in state.hpp. DVIEW changes the view only. Use [scene files and patches](SCENES.md) to edit entities. Use this interface from a terminal, Codex or Claude Code. No agent credentials are used by the renderer.

## Reproduce a view

In the extracted preview directory, run the following in PowerShell. Each invocation must have its own new output directory. The parent must already exist. Piping the GUI executable to Out-Null makes PowerShell wait for it.

```powershell
$out = Join-Path $env:TEMP ("Meridian-" + [guid]::NewGuid())
& .\Viewport.exe --run .\examples\Blue-hour.dview $out 1600 900 | Out-Null
if ($LASTEXITCODE -ne 0) { throw "Render failed. Check $out\result.json if present." }
Get-Content (Join-Path $out 'result.json') | ConvertFrom-Json
Invoke-Item (Join-Path $out 'frame.bmp')
```

Use `--validate INPUT.dview NEW_DIRECTORY` for a dry run with no graphics device. Use `--run INPUT.dview NEW_DIRECTORY [WIDTH HEIGHT]` to render a single frame with no visible window. On Linux invoke the built Viewport binary. Supply arguments separately when spawning a process. Each operation starts from defaults. Do not use the installation or a project as the output directory.

- A successful operation exits 0 with a normalized view.dview and result.json. A render adds a top-down 32-bit frame.bmp. The JSON includes the Vulkan device name, numeric device type, dimensions, sample count, triangle count and an FNV-1a fingerprint of row-major RGBA8 bytes. Compare fingerprints on the same renderer, driver, device and resolution. A matching fingerprint alone cannot judge visual quality.
- An error exits 1. If the new directory was created and writable, result.json contains ok=false and error. An existing folder is refused before reading the input. Check exit status before consuming any results.
- F12 pauses the desktop animation, writes the same artifacts plus a full scene and an entity report under %LOCALAPPDATA%\DAEDALUS\Captures and opens the new folder. F9 loads a view from camera defaults and pauses, keeping the current entities. Use the recorded width and height for exact framing. Preview dimensions follow the current window.
- A script cannot run programs, access other files or change a project. The caller supplies only input and output paths. Check the proposed camera and lighting in Studio before using an agent's capture for an artistic decision.

## Write a view

Read [the command catalog](../contracts/viewport.json) for ordered arguments, numeric bounds and enumeration values. The header is mandatory. Use ASCII, LF or CRLF, one command per line and a dot for decimals. Lines beginning with # and empty lines are ignored. The budget is 64 KiB, 256 commands and 512 bytes per command. Invalid input leaves the current session unchanged. Undo and redo operate on up to 128 previous changes. Loading an entire view in the desktop UI is one undo step.

```text
DVIEW 1
camera.preset 1
camera.orbit 12 5
camera.pan 0 0.4
camera.zoom 0.95
light.set 2
exposure.set 1.1
time.set 6.5
grid.set 0
mode.set 0
```

Camera angles are degrees. Y is up. At zero yaw and pitch the camera looks from positive Z toward its target. Orbit changes yaw and pitch, pan moves the target in camera right/up units and zoom multiplies the orbit distance. The orbit wraps yaw. Pitch, radius and pan are clamped to the catalog's camera limits. Presets change camera properties only. Time is a fixed animation sample in seconds. Reset restores all defaults. Live playback advances the same time value without creating undo entries.

## Build and verify

Vulkan headers are optional for the rest of Studio. For Viewport, install Vulkan headers or point VULKAN_SDK at the SDK root before configuring CMake. The executable dynamically loads the system Vulkan runtime. A compatible graphics driver is required for rendering. The checked-in SPIR-V pack needs no shader compiler on the end user's machine. To change shaders, edit shaders/meridian.hlsl, then run `python tools/shaders.py` from the repository root with glslangValidator and spirv-val on PATH. Commit both source and regenerated pack.

Configure with `-DDAEDALUS_VULKAN_TESTS=ON` on a rendering machine to exercise actual rendering during CTest. Python 3 enables an additional command catalog and CLI test. Running `Viewport --self-test` exercises rendering without writing files. Test the Win32 display path separately by opening the window, changing views, minimizing, restoring, resizing and capturing. The current renderer serializes frames and waits for the graphics queue. FPS is a live diagnostic, not a benchmark.
