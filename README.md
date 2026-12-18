# Marrow

Marrow is a minimal 2D game engine core library written in `jkindrix/blood`. It targets SDL3 3.4 for windowing and Vulkan 1.3 dynamic rendering through a flat C11 static library (`libmarrow_platform.a`).

## Scope and status

Through `v0.5.0`, Marrow covers math, SDL3 windowing and input, and a Vulkan 1.3 2D renderer. ECS, physics, audio, networking, and scene editors are out of scope.

| Milestone | Scope | Status |
| --- | --- | --- |
| `v0.1.0` | Toolchain spike, `tools/marrow.sh`, C11 SDL3/Vulkan shim, `PlatformError`, `Window`, `clear_window` | Complete |
| `v0.2.0` | Pure Blood 2D math, `Camera2D`, SDL3 input state, effects, fixed-timestep loop | Complete |
| `v0.3.0` | Vulkan 2D sprite batcher, textures, `FrameToken`, blend modes | Planned |
| `v0.4.0` | 2D shapes, offscreen render targets, text rendering, frame diagnostics | Planned |
| `v0.5.0` | Public API polish, interactive sandbox, soak check, developer docs | Planned |

## Prerequisites

Install the Blood self-hosted compiler seed (`~/.local/bin/blood`), runtime (`~/.blood/lib/libblood_runtime.a`), stdlib (`~/.blood/stdlib`), and the native packages below.

- `cc` (GCC)
- `llvm20` (`llc`) and `clang20`
- `sdl3` (`3.4.x`)
- `vulkan-headers`, `vulkan-icd-loader`, and `vulkan-validation-layers`
- `shaderc` (`glslc`) and `spirv-tools` (`spirv-val`)

See [docs/toolchain.md](docs/toolchain.md) for exact verified versions, compiler seed hashes, and probe results.

## Quickstart

Run the driver from the repository root.

```bash
tools/marrow.sh check
tools/marrow.sh test
tools/marrow.sh build
tools/marrow.sh run clear_window
tools/marrow.sh run input_camera
```

All driver subcommands work with no extra environment variables.

| Command | Action |
| --- | --- |
| `tools/marrow.sh check` | Build shaders and `libmarrow_platform.a`, enforce the `@unsafe` boundary, and compile all Blood units under the `GAP-16` warning gate |
| `tools/marrow.sh test [filter]` | Build and run `tests/*_test.blood` with `MARROW_VK_VALIDATION=1` |
| `tools/marrow.sh build [target]` | Build shaders, `libmarrow_platform.a`, and example binaries under `build/bin/` |
| `tools/marrow.sh run <target> [-- args]` | Build and run an example binary (pass `--max-frames N` to exit automatically) |
| `tools/marrow.sh shaders` | Compile `shaders/*.{vert,frag}` with `glslc` and validate with `spirv-val` |
| `tools/marrow.sh clean` | Remove `build/` and any stray `.blood-cache/` directories |

To run the live demos with Vulkan validation enabled for 10 frames:

```bash
MARROW_VK_VALIDATION=1 tools/marrow.sh run clear_window -- --max-frames 10
MARROW_VK_VALIDATION=1 tools/marrow.sh run input_camera -- --max-frames 10
```

In `input_camera`, press `W`, `A`, `S`, `D` or the arrow keys to pan the camera. Scroll the mouse wheel or press `=` and `-` to zoom. Press `Q` and `E` to rotate, `R` to reset, and `Escape` to quit. Resize the window to test HiDPI viewport updates.

## Minimal example

Consumers import `marrow` and handle platform failures through the non-resumptive `PlatformError` effect. Always construct handlers with braces (`with CatchPlatformError {} handle { ... }`) and suffix `f32` literals.

```blood
mod marrow;
use marrow.error.{PlatformError, CatchPlatformError};

fn run() -> i32 / {PlatformError} {
	let cfg = marrow.window.WindowConfig.windowed("Hello Marrow", 1280u32, 720u32);
	let win = marrow.window.Window.create(&cfg);
	let color = marrow.window.ClearColor.rgba(0.1f32, 0.2f32, 0.3f32, 1.0f32);
	while !win.should_close() {
		win.begin_clear(&color);
		win.end_frame();
	}
	win.destroy();
	0
}

fn main() -> i32 {
	with CatchPlatformError {} handle {
		run()
	}
}
```

## Repository layout

```text
docs/
  architecture.md        Layering, safety boundary, error model, v0.2.0 subsystems, and build driver
  toolchain.md           Verified Blood seed, host packages, and compiler probes
examples/
  clear_window.blood     1280x720 SDL3 + Vulkan 1.3 color-cycling window demo
  input_camera.blood     Live WASD/wheel/resize/Escape camera demo on effects and FixedTimestepLoop
native/marrow_platform/
  marrow_platform.h      Flat C11 public API header (no SDL or Vulkan includes)
  platform_internal.h    Internal context struct, input ring buffer, and module prototypes
  sdl_window.c           SDL3 windowing, 256-entry event ring, and size queries
  vk_context.c           Vulkan 1.3 instance, validation messenger, device, and lifecycle
  vk_swapchain.c         Swapchain, 2 frames in flight, dynamic rendering, and offscreen readback
src/marrow/
  mod.blood              Public module exports (keeps backend private)
  error.blood            PlatformErrorCode, PlatformError effect, and CatchPlatformError handler
  window.blood           Safe Window, WindowConfig, ClearColor, Extent2D, and RgbaPixel API
  math.blood             Pure Blood Vec2, Vec3, Vec4, Mat3, Mat4, Rect, Color, and Transform2D
  camera.blood           Orthographic Camera2D with HiDPI scaling and Vulkan NDC transforms
  input.blood            Typed KeyCode, MouseButton, RawInputEvent, and InputState edge tracker
  effects.blood          Single-op Clock, Input, and Window effects, request structs, and re-exports
  loop.blood             FixedTimestepLoop with accumulator clamping and alpha interpolation
  backend/
    mod.blood            Internal backend module
    native.blood         Sole file containing bridge "C", @unsafe, and raw pointers
    sdl_vulkan.blood     Live safe handlers (SdlClock, SdlInput, SdlWindow)
    headless.blood       Deterministic replay handlers (ReplayClock, ReplayInput, ReplayWindow)
tests/
  camera_test.blood      Vulkan NDC corners, round-trips, HiDPI, and boundary-guard tests
  clear_color_test.blood Headless offscreen Vulkan clear-color RGBA readback test
  input_test.blood       Key/mouse edges, repeat, delta accumulation, resize, quit, and focus loss
  math_test.blood        Vector, matrix, Vulkan ortho, rect, color, and Transform2D tests
  platform_error_test.blood Simulated failure, invalid argument, and headless lifecycle test
  replay_test.blood      FixedTimestepLoop clamping, bit-identical replay, and headless handler test
tools/
  marrow.sh              Single-command shader, C11, Blood, safety, and test driver
```

## Documentation

- [docs/architecture.md](docs/architecture.md) covers module boundaries, the `PlatformError` model, the C11 platform shim, and the two-stage build pipeline.
- [docs/toolchain.md](docs/toolchain.md) records the verified `jkindrix/blood` seed, host prerequisites, and compiler probe outputs.

## License

MIT. See [LICENSE](LICENSE).
