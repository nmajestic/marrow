# Marrow toolchain reference

This document records the verified `jkindrix/blood` compiler seed, host package versions, link pipeline, and empirical probe results used by Marrow.

## Blood compiler seed

The local wrapper script `~/.local/bin/blood` exports `BLOOD_RUST_RUNTIME` and `BLOOD_STDLIB_PATH`, selects LLVM tools from `/usr/lib/llvm20/bin`, and executes `~/.blood/bin/blood`.

| Field | Value |
| --- | --- |
| Wrapper | `~/.local/bin/blood` |
| Binary | `~/.blood/bin/blood` |
| `blood version` | `Blood Compiler 0.1.0` (`x86_64-unknown-linux-gnu`) |
| Seed commit | `363a8e145202889104c000e0dd867e2b55a63d6f` |
| Seed date | `2026-12-12T18:23:41Z` |
| Binary size | `16421008` bytes |
| Binary MD5 | `02cce0ab9f28a19d3e4aaa8123db4fb7` |
| Runtime archive | `~/.blood/lib/libblood_runtime.a` (MD5 `7545e621c4a95abd4b4897dfa9049bf7`) |
| Stdlib path | `~/.blood/stdlib` -> `~/.local/share/blood/stdlib` |
| Checkout HEAD | `3ceccbd2d0a57d43bf6d45a197fdc90d553eddf2` (`2026-12-12T21:29:16Z`) |

`blood version` reports `LLVM: 18` as a hardcoded string. The wrapper actually sets `LLC=/usr/lib/llvm20/bin/llc` and `CLANG=/usr/lib/llvm20/bin/clang`.

## Host prerequisites

All versions below were verified directly on the development machine.

| Component | Version or path |
| --- | --- |
| `cc` | GCC `16.2.1 20260810` |
| `llvm20` | `20.1.8-1` (`/usr/lib/llvm20/bin/llc`) |
| `clang20` | `20.1.8-1` (`/usr/lib/llvm20/bin/clang`) |
| `sdl3` | `3.4.22-1` (`pkg-config --libs sdl3` returns `-lSDL3`) |
| `vulkan-headers` | `1:1.4.370.0-1` (`/usr/include/vulkan/vulkan.h`) |
| `vulkan-validation-layers` | `1.4.370.0-1` (`VK_LAYER_KHRONOS_validation` `1.4.370`) |
| `vulkan-icd-loader` | `1:1.4.370.0-1` |
| `shaderc` | `2026.5-1` (`glslc 2026.5`) |
| `spirv-tools` | `1:1.4.370.0-1` (`spirv-val v2026.5`) |
| Vulkan GPU0 | AMD Radeon 660M (`RADV REMBRANDT`, Mesa `26.3.2-arch1.1`, Vulkan `1.4.363`) |
| Vulkan GPU1 | NVIDIA GeForce RTX 2050 (driver `620.85.02`, Vulkan `1.4.357`) |

## Two-stage build and link pipeline

`blood build` hardcodes `-lm -ldl -lpthread` and does not accept extra `-l` flags. Marrow compiles Blood to an object file and links the final binary with `cc`.

```bash
cc -std=c11 -fPIC -Wall -Wextra -Werror -c native/marrow_platform/*.c
ar rcs build/libmarrow_platform.a build/native/*.o

~/.local/bin/blood build --no-cache --no-color --emit obj \
    -o build/blood/<name>.ll build/stage/src/<name>.blood

cc build/blood/<name>.o build/libmarrow_platform.a \
    ~/.blood/lib/libblood_runtime.a \
    -Wl,-z,muldefs -lSDL3 -lvulkan -lm -ldl -lpthread -pie \
    -o build/bin/<name>
```

Module resolution only searches `<parent_dir(entry)>/<name>.blood` and `<parent_dir(entry)>/<name>/mod.blood` (except `mod std;`, which uses `$BLOOD_STDLIB_PATH/mod.blood`). There is no include-path flag, and `blood check` rejects entry files without `fn main()` (`E0221`). `tools/marrow.sh` stages entry files under `build/stage/src/` with a symlink `marrow -> src/marrow` and sets `BLOOD_CACHE` inside `build/`.

Because `find_loaded_module` checks `<dir>/<name>.blood` before `<dir>/<name>/mod.blood`, declaring a directory module twice triggers `E0101` (`duplicate definition`). Declare `mod backend;` once in `src/marrow/mod.blood` and reference `backend.native.*` from sibling modules.

## Verified language and ABI probes

Each probe below ran in an isolated temporary directory against `~/.local/bin/blood`.

### Two-stage linking and `bridge "C"` ABI

Probe A compiled a C11 static archive exporting `i32` arithmetic, `f32` arithmetic, a 4-float struct (`{ float r, g, b, a; }`) passed by pointer, and an opaque handle created through `SpikeCtx **out_ctx`.

Observed output (exit code `0`):

```text
42
0.75
0
0.25
0.75
77
```

Two rules were confirmed by Probe A failures before it passed:

- Inside `bridge "C" Name { ... }`, foreign function signatures must qualify bridge struct names (`*const Name.StructName`, `*mut Name.StructName`). Bare names fail HIR lowering with `E0203`.
- Untyped float literals in `f32` positions can emit an `f64` hex constant into a `store float` LLVM instruction that `llc` rejects (`floating point constant invalid for type`). Always suffix `f32` literals with `f32`.
- `pub const` declarations lower to zero-argument getter functions without `!dbg` metadata, triggering `llc` debug-info warnings when called from functions with debug info. `src/marrow/backend/native.blood` exposes internal integer constants as `pub fn` helpers so compiler and `llc` output stays warning-free.
- Three-segment handler paths (`with marrow.error.CatchPlatformError {} handle { ... }`) fail parsing with `E0100` (`expected 'handle', found '{'`). Import handlers via `use marrow.error.{PlatformError, CatchPlatformError};` and write `with CatchPlatformError {} handle { ... }`.
- Raw integer-to-pointer casts (such as `0usize as *mut u8`) require an `@unsafe` block (`E0238`).
- `String` and `Vec` have no `.as_ptr()` method in this compiler seed. `src/marrow/backend/native.blood` allocates temporary buffers via `malloc`, copies bytes with `ptr_write_u8` or `ptr_read_u8`, invokes C, and calls `free`.

### `GAP-15` effect return size and `&mut` out-parameters

Probe B1 defined an effect operation returning a 16-byte struct `{ a: i64, b: i64 }`. Blood rejected it at codegen (exit code `1`):

```text
[E0806] not yet implemented: the result of this `perform` is 16 bytes (LLVM type `{ i64, i64 }`), but values wider than 8 bytes cannot yet cross `perform`/`resume` or a handler's `return` clause
```

Probe B2 passed `out: &mut Wide` and returned `i32`. It compiled, linked, printed `300`, and exited `0`.

Probe B3 verified a non-resumptive error effect (`effect E { op fail(code: i32) -> i32; }`) with handler body `op fail(code) { code }`. It skipped post-`perform` code, printed `16`, and exited `0`. Note that Blood checks handler operation bodies against the effect operation's declared return type, so non-resumptive error handlers return a scalar `i32` code.

### `linear` ownership qualification

Probe C1 tested `linear struct Tok { id: i32 }` directly. The parser rejected it (exit code `1`):

```text
error[E0103]: expected declaration, found `linear`
```

In this compiler seed, `linear` is a binding and parameter qualifier (`let t: linear Tok = ...`, `fn consume(t: linear Tok)`), not a `struct` keyword modifier.

- Probe C2 (unconsumed `let t: linear Tok`): `blood check` exited `1` with `error[E0801]: linear value not consumed`.
- Probe C3 (passed twice to `consume`): `blood check` exited `1` with `error[E0802]: linear value used more than once`.
- Probe C4 (consumed once): compiled, linked, printed `7`, and exited `0`.

### `GAP-16` imported-module warning output

Probe D imported `mod bad_mod;` where `bad_mod.blood` contained `pub fn bad() -> i32 { true }`. `blood build --no-cache --no-color --emit obj` exited `0` while printing:

```text
warning[E0201]: type mismatch
  --> /tmp/marrow_spike_129005/bad_mod.blood:1:21
   |
 1 | pub fn bad() -> i32 { true }
   |                     ^^^^^^^^
  = note: expected `i32`
  = note: found `bool`
  = phase: typecheck

warning: 1 type error(s) in imported modules reported as warnings (issue #4); these will become errors
```

`tools/marrow.sh` captures combined compiler output and exits non-zero if any imported-module warning appears.

### `GAP-13` handler construction syntax

Probe E ran `with CatchE handle { 0 }`. Type checking succeeded, but LLVM codegen emitted invalid IR and `llc` failed (exit code `1`):

```text
error: use of undefined value '@__handler_reg_idx_4294967295'
```

Always construct handlers with braces: `with CatchE {} handle { ... }`.

### `v0.2.0` compiler seed findings

Five additional seed `363a8e14` quirks were hit and verified during `v0.2.0` implementation.

- Non-dyadic `f32` literals (such as `3.14159265f32` or `0.0001f32`) emit `f64` hex constants into `store float` instructions that `llc` rejects. Write them as `<val>f64 as f32` with an explicit `f64` suffix. Exact binary32 dyadic values (`0.0f32`, `0.25f32`, `0.5f32`, `1.0f32`, `2.0f32`, integers) work with `f32`.
- Continuation lines starting with `-` or `+` are parsed as new unary statements, silently dropping the previous line's term (`Mat3.determinant` returned `2.17309` instead of `6` before the fix). Place binary operators at line ends or split terms into `let` bindings.
- `@__blood_register_handlers()` omits the `getelementptr` index for handlers with two or more operations, overwriting slot 0 and leaving slots `1..N-1` uninitialized. `input_camera` and `replay_test` segfaulted in `blood_yield_to_handler` until `Clock` and `Window` became single-op `dispatch(req: &mut ...)` effects.
- Inside a `deep handler` op body whose effect lives in another module, writing `out.field = ...` or `*out = ...` directly fails MIR lowering or type checking. Pass every op parameter into a typed helper function in the handler's module.
- Nesting a `with ... handle` expression directly as the body of another `with ... handle` expression emitted a double-dereference in `body_fn_return` in `replay_test`. Wrap each handler layer in its own helper function.
- `raw` is a reserved keyword in this seed, and call sites do not auto-coerce `&mut T` arguments to `&T` parameters.

## Compiler rules enforced across Marrow

- `GAP-12`: Do not call unimplemented print or file builtins (`print_f32`, `println_f32`, `print_f64`, `println_f64`, `print_bool`, `println_bool`, `print_u64`, `println_u64`, `print_char`, `file_open`, `file_close`, `file_size`, `read_int`, `args_join`). Use `println_str`, `print_str`, `println_int`, `print_int`, `println_i64`, `f32_to_string`, `f64_to_string`, and `format!`. Load binary assets through `marrow_platform`.
- `GAP-13`: Always write `with Handler {} handle { ... }` with braces.
- `GAP-15`: Keep effect operation results and `with ... handle` results to 8 bytes or less. Pass larger values through `&mut` parameters.
- `GAP-16`: `tools/marrow.sh check` fails non-zero when any warning matches imported module output or references `src/marrow/`.
- `GAP-19`: `&v[i]` takes a reference to a copy of the element. Write updates back by index (`v[i] = ...`).
- `GAP-20`: Never return a reference to a local variable (`E0503` lacks source locations).
- Use single-shot effects only (tail-resumptive handlers for stateful effects, non-resumptive handlers for `PlatformError`).
- Keep every Blood `effect` single-op (use a typed request/command `&mut` struct and wrapper functions). In seed `363a8e14`, `@__blood_register_handlers()` omits the `getelementptr` index for handlers with two or more operations, overwriting slot 0 and leaving slots `1..N-1` uninitialized.
- Write non-dyadic decimal `f32` literals as `<val>f64 as f32` (with an explicit `f64` suffix). Exact binary32 dyadic literals (`0.0f32`, `0.25f32`, `0.5f32`, `1.0f32`, integers) can use `f32`.
- Never start a continuation line with `-`, `+`, `&&`, or `||`. The parser treats a leading `-` or `+` on a new line as a new unary statement and drops the prior line.
- Delegate cross-module handler op `&mut` parameters to a typed helper function inside the handler's module.
- Wrap nested `with ... handle` handler layers in helper functions rather than nesting `with` directly as the body of another `with`.
- Do not name variables `raw`, and match `&mut T` explicitly on read-only helpers called from `&mut` handler state fields.
- Keep all `struct`, `enum`, `trait`, `effect`, and `handler` declarations at module scope.
- Keep every `@unsafe` block, raw pointer (`*const`, `*mut`), and `bridge "C"` declaration inside `src/marrow/backend/native.blood`. Never re-export `backend`.

## Reproducing the probes

To re-verify the compiler seed and package versions:

```bash
cat ~/.local/share/blood/bootstrap/seed.meta
md5sum ~/.blood/bin/blood ~/.blood/lib/libblood_runtime.a
~/.local/bin/blood version
cc --version | head -n 1
/usr/lib/llvm20/bin/clang --version | head -n 1
/usr/lib/llvm20/bin/llc --version | head -n 2
pkg-config --modversion sdl3 vulkan
pacman -Q vulkan-headers vulkan-validation-layers vulkan-icd-loader shaderc spirv-tools llvm20 clang20
```

To test the two-stage link and `GAP-16` gate on the repository itself, run:

```bash
tools/marrow.sh check && tools/marrow.sh test
```
