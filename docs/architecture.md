# Marrow architecture

This document explains how Marrow separates safe Blood code from SDL3 and Vulkan 1.3, how errors cross the FFI boundary, and how `tools/marrow.sh` builds and checks the repository.

## Layering

Marrow routes every platform and GPU call through one narrow C11 boundary.

```text
Consumer Blood code (examples/, tests/, user apps)
        |
        v
Public Blood API (mod.blood, error, window, math, camera, input, effects, loop)
        |
        v
Backend handlers (backend/sdl_vulkan.blood, backend/headless.blood; zero @unsafe)
        |
        v
Private FFI boundary (src/marrow/backend/native.blood)
        |   bridge "C" MarrowNative
        v
C11 static library (build/libmarrow_platform.a)
  native/marrow_platform/{marrow_platform.h, platform_internal.h, sdl_window.c, vk_context.c, vk_swapchain.c}
        |
        v
SDL3 3.4 + Vulkan 1.3 dynamic rendering
```

Each layer has one job:

- `src/marrow/error.blood` and `src/marrow/window.blood` expose safe value types (`Extent2D`, `ClearColor`, `RgbaPixel`, `WindowConfig`, `Window`, `PlatformErrorCode`) and the `PlatformError` effect.
- `src/marrow/math.blood`, `src/marrow/camera.blood`, `src/marrow/input.blood`, and `src/marrow/loop.blood` hold pure Blood math, orthographic projection, input edge state, and fixed-timestep scheduling with zero FFI dependencies.
- `src/marrow/effects.blood` declares single-op `Clock`, `Input`, and `Window` effects with typed request structs, wrapper functions, and public re-exports of the safe backend handlers.
- `src/marrow/backend/sdl_vulkan.blood` and `src/marrow/backend/headless.blood` implement live SDL3/Vulkan handlers and deterministic replay handlers with zero `@unsafe` blocks and zero raw pointers.
- `src/marrow/backend/native.blood` wraps `MarrowNative` foreign functions and stores the opaque C context pointer as a private `u64` inside `NativeWindowHandle`.
- `native/marrow_platform/` isolates SDL3 headers, Vulkan `pNext` chains, event translation, memory allocation, synchronization, and debug messengers behind flat C11 POD structs and integer error codes.

## Safety boundary

Raw pointers, `@unsafe` blocks, and `bridge "C"` declarations live only in `src/marrow/backend/native.blood`. Both `src/marrow/backend/sdl_vulkan.blood` and `src/marrow/backend/headless.blood` stay safe Blood with zero `@unsafe` blocks and zero raw pointers. `src/marrow/effects.blood` re-exports their safe handler state types and handlers so consumers never import `marrow.backend`. Because `String` and `Vec` lack `.as_ptr()` in the current Blood seed, `native.blood` copies strings and RGBA readback buffers through temporary `malloc` allocations and frees them before returning.

`src/marrow/mod.blood` declares `mod backend;` privately and never re-exports `backend`, `native`, or `MarrowNative`.

`tools/marrow.sh check` enforces three rules automatically:

1. No `.blood` file outside `src/marrow/backend/native.blood` contains `@unsafe`, `*const `, or `*mut ` (after stripping `//` comments).
2. `src/marrow/mod.blood` does not contain `pub mod backend` or re-export `backend`, `native`, or `MarrowNative`.
3. No file under `examples/` or `tests/` references `MarrowNative`, `marrow.backend`, or `backend.native`.

## Error model

C functions return `int32_t` error codes defined in `enum MarrowPlatformError` (`0` for `MARROW_OK`, `1` through `16` for specific failures). Inside `src/marrow/window.blood`, `fail_if_err` performs `error.PlatformError.fail(rc)` whenever a native call returns non-zero.

```blood
pub effect PlatformError {
	op fail(code: i32) -> i32;
}

pub deep handler CatchPlatformError for PlatformError {
	return(x) { x }
	op fail(code) { code }
}
```

Three Blood compiler constraints shape this API:

- `GAP-13`: Always construct handlers with braces (`with CatchPlatformError {} handle { ... }`). Bare handler names emit invalid LLVM IR.
- `GAP-15`: Effect operation results and `with ... handle` results must be 8 bytes or less. Returning `i32` keeps both within the limit, and larger values use `&mut` out-parameters.
- Parser rule: Three-segment handler paths fail parsing (`E0100`). Consumers import the handler with `use marrow.error.{PlatformError, CatchPlatformError};` and write `with CatchPlatformError {} handle { ... }`.

`CatchPlatformError` is non-resumptive. When `PlatformError.fail` fires, statements after the failing call do not run and the `with ... handle` expression evaluates to the integer error code. Callers convert the code to a readable string with `marrow.error.error_code_name(rc)`.

## Math and camera conventions

`src/marrow/math.blood` provides `Vec2`, `Vec3`, `Vec4`, `Mat3`, `Mat4`, `Rect`, `Color`, and `Transform2D` in pure Blood.

- Coordinate system is right-handed (`+X` right, `+Y` up, `+Z` toward the viewer).
- `Mat3` and `Mat4` store entries column-major (`col * 3 + row` and `col * 4 + row`) with column vectors on the right (`M * v`).
- `Mat4.ortho_vulkan` maps `x` in `[left, right]` to NDC `[-1, +1]`, `top` to NDC `-1`, `bottom` to NDC `+1`, `-near` to NDC `0`, and `-far` to NDC `1`.
- `Camera2D` in `src/marrow/camera.blood` keeps `position`, `zoom`, `rotation`, `viewport_width`, `viewport_height`, and `pixel_scale` private. Constructors and mutators reject non-positive zoom, viewport size, and pixel scale and preserve the prior valid state.
- `Camera2D.set_viewport_from_extents` accepts logical and framebuffer `Extent2D` values from the window to derive `pixel_scale` for HiDPI displays.

## Input ring and edge tracking

Raw SDL3 event structs and scancode constants never leave `native/marrow_platform/sdl_window.c`.

- `sdl_window.c` translates SDL3 keyboard, mouse button, mouse motion, mouse wheel, resize, focus, and quit events into flat 32-byte `MarrowRawInputEvent` POD structs verified with `_Static_assert`.
- Events enter a 256-entry ring buffer (`MARROW_INPUT_RING_CAPACITY`). When the ring fills, the push drops the oldest event and increments `input_dropped`.
- Canonical dense enums `MarrowKeyCode` (`0..68`) and `MarrowMouseButton` (`0..5`) mirror Blood's `KeyCode` and `MouseButton` enums in `src/marrow/input.blood`.
- `InputState.begin_frame()` resets per-frame edge flags (`just_pressed`, `just_released`, `is_repeated`), motion deltas, scroll deltas, focus-transition flags, and resize flags while keeping held state, cursor position, `has_focus`, and `quit_requested`.
- Window focus loss clears every held key and mouse button and marks only the previously held inputs as `just_released`.

## Effects, replay handlers, and fixed-timestep loop

Simulation code runs identically against a live SDL3 window or scripted headless inputs through three effects in `src/marrow/effects.blood`.

- `Clock`, `Input`, and `Window` are each single-op effects returning `i32` to obey `GAP-15` and avoid Blood seed `363a8e14`'s multi-op handler registration bug.
- `ClockRequest` and `WindowRequest` carry operation tags and `&mut` output fields behind wrapper functions (`clock_now_nanos`, `clock_delta_seconds`, `window_should_close`, `window_request_close`, `window_logical_size`, `window_pixel_size`, `window_begin_clear`, `window_end_frame`).
- `src/marrow/backend/sdl_vulkan.blood` provides `SdlClock`, `SdlInput`, and `SdlWindow` backed by `blood_clock_nanos()` and `marrow.window.Window`.
- `src/marrow/backend/headless.blood` provides `ReplayClock`, `ReplayInput`, and `ReplayWindow` backed by deterministic delta queues and flat parallel input vectors (`event_frames`, `events`).
- `FixedTimestepLoop` in `src/marrow/loop.blood` clamps negative or oversized frame deltas to `max_frame_dt`, caps steps per frame at `max_steps_per_frame` (dropping leftover accumulator to prevent spiral-of-death stalls), and exposes `alpha()` and `alpha_f32()` for render interpolation.

## C11 platform shim

`native/marrow_platform/marrow_platform.h` exposes no SDL3 or Vulkan headers. Consumers see an opaque `MarrowPlatformContext` handle, flat POD structs (`MarrowWindowDesc`, `MarrowExtent2D`, `MarrowClearColor`), and integer return codes.

### Windowing (`sdl_window.c`)

- Initializes SDL video (`SDL_Init(SDL_INIT_VIDEO)`) with a static reference count so multiple windows share one subsystem init and `SDL_Quit()` runs only after the last windowed context closes.
- Skips SDL initialization completely when `MARROW_WINDOW_FLAG_HEADLESS` is set.
- Creates resizable, high-pixel-density Vulkan windows (`SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY`).
- Maps `SDL_EVENT_QUIT` and `SDL_EVENT_WINDOW_CLOSE_REQUESTED` to `should_close`, and maps `SDL_EVENT_WINDOW_RESIZED` and `SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED` to `need_swapchain_recreate`.

### Vulkan context and validation (`vk_context.c`)

- Enables `VK_LAYER_KHRONOS_validation` and `VK_EXT_debug_utils` when `MARROW_WINDOW_FLAG_VALIDATION` is set or `MARROW_VK_VALIDATION=1` is present in the environment. Returns `MARROW_ERR_VK_VALIDATION_UNAVAILABLE` if validation was requested without the layer installed.
- Selects the first physical device supporting Vulkan 1.3, `dynamicRendering`, `synchronization2`, a graphics queue, and (in windowed mode) a present queue plus `VK_KHR_swapchain`. Prefers hardware GPUs over software devices.
- Attaches a `VkDebugUtilsMessengerCreateInfoEXT` to `VkInstanceCreateInfo.pNext` with `pUserData = ctx` and keeps `ctx` allocated until after `vkDestroyInstance` returns. Leak warnings emitted during instance destruction update `ctx->validation_*_count`, get copied into `g_last_destroy_validation_issues`, and cause `marrow_platform_destroy` to return `MARROW_ERR_VK_VALIDATION_FAILED`.

### Swapchain, dynamic rendering, and headless readback (`vk_swapchain.c`)

- Uses `MARROW_MAX_FRAMES_IN_FLIGHT = 2` with per-frame command buffers, `image_available` semaphores, and signaled-by-default `in_flight` fences.
- Allocates `render_finished` semaphores per swapchain image rather than per frame in flight so presentation never reuses a semaphore still in use by the swapchain.
- Prefers `VK_FORMAT_B8G8R8A8_UNORM` or `VK_FORMAT_R8G8B8A8_UNORM` with `VK_PRESENT_MODE_FIFO_KHR` in windowed mode, skipping rendering cleanly when the pixel extent is `0x0` (minimized) and flagging recreation on `VK_ERROR_OUT_OF_DATE_KHR` or `VK_SUBOPTIMAL_KHR`.
- Uses `VK_FORMAT_R8G8B8A8_UNORM` in headless mode so clear colors map linearly to exact `[R, G, B, A]` bytes. `marrow_platform_end_frame` transitions the offscreen image to `TRANSFER_SRC_OPTIMAL`, copies it into a host-visible coherent staging buffer, adds a host-read barrier, submits, and waits on the frame fence before `marrow_platform_readback_rgba` copies the bytes out.

## Build driver

`tools/marrow.sh` owns the entire build and verification flow so Blood's compiler limitations stay contained in one script.

1. `cmd_shaders` compiles `shaders/*.vert` and `shaders/*.frag` with `glslc --target-env=vulkan1.3` to temporary files, validates every output with `spirv-val --target-env vulkan1.3`, and moves each `.spv` into `build/shaders/`.
2. `build_native` compiles `native/marrow_platform/*.c` with `cc -std=c11 -fPIC -Wall -Wextra -Werror` and archives `build/libmarrow_platform.a` atomically.
3. `stage_blood_entry` links `build/stage/src/marrow` to `src/marrow` and symlinks the entry `.blood` file next to it. This works around Blood's `base_dir`-only module resolution without touching `src/`, `examples/`, or `tests/`.
4. `compile_blood_obj` runs `blood build --no-cache --no-color --emit obj` with `BLOOD_CACHE` directed into `build/blood-cache/`. It fails non-zero if `blood` exits non-zero or if the captured log contains any `GAP-16` imported-module warning, line-leading `warning:` diagnostic, or warning alongside `src/marrow/`.
5. `link_blood_bin` links the Blood object file, `build/libmarrow_platform.a`, and `~/.blood/lib/libblood_runtime.a` via `cc` with `-Wl,-z,muldefs -lSDL3 -lvulkan -lm -ldl -lpthread -pie`.

Because Blood's `find_loaded_module` checks `<dir>/<name>.blood` before `<dir>/<name>/mod.blood`, declaring a directory module twice triggers `E0101`. `src/marrow/mod.blood` declares `mod backend;` once, and sibling modules reference `backend.native.*` directly.
