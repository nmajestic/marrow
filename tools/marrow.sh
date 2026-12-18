#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$REPO_ROOT/build"
BLOOD="${BLOOD:-$HOME/.local/bin/blood}"
BLOOD_RUNTIME="${BLOOD_RUST_RUNTIME:-$HOME/.blood/lib/libblood_runtime.a}"
CC="${CC:-cc}"
GLSLC="${GLSLC:-glslc}"
SPIRV_VAL="${SPIRV_VAL:-spirv-val}"
export BLOOD_CACHE="$BUILD_DIR/blood-cache"

usage() {
	cat <<'EOF'
Usage: tools/marrow.sh <command> [args]

Commands:
    shaders            Compile shaders/*.{vert,frag} with glslc and validate with spirv-val
    build [target]     Build shaders, libmarrow_platform.a, and example binary(ies)
    check              Run shaders, native build, safety boundary check, and Blood GAP-16 check
    test [filter]      Build and run tests/*_test.blood with Vulkan validation enabled
    run <target> [..]  Build and execute an example target (e.g. clear_window)
    clean              Remove build/ and stray .blood-cache directories
    help               Print this message
EOF
}

require_tool() {
	local tool="$1"
	if ! command -v "$tool" >/dev/null 2>&1 && [ ! -x "$tool" ]; then
		echo "error: required tool not found: $tool" >&2
		exit 1
	fi
}

cmd_shaders() {
	local out_dir="$BUILD_DIR/shaders"
	mkdir -p "$out_dir"

	shopt -s nullglob
	local sources=("$REPO_ROOT"/shaders/*.vert "$REPO_ROOT"/shaders/*.frag)
	shopt -u nullglob

	if [ "${#sources[@]}" -eq 0 ]; then
		echo "shaders: none found"
		return 0
	fi

	require_tool "$GLSLC"
	require_tool "$SPIRV_VAL"

	local src base tmp out
	for src in "${sources[@]}"; do
		base="$(basename "$src")"
		out="$out_dir/${base}.spv"
		tmp="${out}.tmp"
		"$GLSLC" --target-env=vulkan1.3 "$src" -o "$tmp"
		"$SPIRV_VAL" --target-env vulkan1.3 "$tmp"
		mv "$tmp" "$out"
		echo "shaders: ok $base -> build/shaders/${base}.spv"
	done
}

build_native() {
	local native_src_dir="$REPO_ROOT/native/marrow_platform"
	local native_out_dir="$BUILD_DIR/native"
	mkdir -p "$native_out_dir"

	shopt -s nullglob
	local c_files=("$native_src_dir"/*.c)
	shopt -u nullglob

	if [ "${#c_files[@]}" -eq 0 ]; then
		echo "native: no C sources found"
		return 0
	fi

	require_tool "$CC"
	require_tool ar

	local objs=()
	local c_file stem obj
	for c_file in "${c_files[@]}"; do
		stem="$(basename "$c_file" .c)"
		obj="$native_out_dir/${stem}.o"
		"$CC" -std=c11 -fPIC -Wall -Wextra -Werror -I"$native_src_dir" -c "$c_file" -o "${obj}.tmp"
		mv "${obj}.tmp" "$obj"
		objs+=("$obj")
	done

	local archive="$BUILD_DIR/libmarrow_platform.a"
	local archive_tmp="${archive}.tmp"
	rm -f "$archive_tmp"
	ar rcs "$archive_tmp" "${objs[@]}"
	mv "$archive_tmp" "$archive"
	echo "native: ok build/libmarrow_platform.a (${#objs[@]} object(s))"
}

stage_blood_entry() {
	local abs_entry="$1"
	local stage_name="$2"
	local stage_dir="$BUILD_DIR/stage/src"
	mkdir -p "$stage_dir"

	if [ -d "$REPO_ROOT/src/marrow" ]; then
		ln -sfn "$REPO_ROOT/src/marrow" "$stage_dir/marrow"
	else
		rm -f "$stage_dir/marrow"
	fi

	local staged="$stage_dir/${stage_name}.blood"
	if [ "$abs_entry" != "$staged" ]; then
		ln -sfn "$abs_entry" "$staged"
	fi
	printf '%s\n' "$staged"
}

check_gap16_log() {
	local log_file="$1"
	local label="$2"
	local failed=0

	if grep -Eq 'warning: [0-9]+ type error\(s\) in imported modules' "$log_file"; then
		failed=1
	fi
	if grep -Eq '^warning(\[E[0-9]+\])?:' "$log_file"; then
		failed=1
	fi
	if grep -Eq '^warning' "$log_file" && grep -Eq 'src/marrow/' "$log_file"; then
		failed=1
	fi

	if [ "$failed" -ne 0 ]; then
		echo "error: GAP-16 warning gate failed for $label:" >&2
		cat "$log_file" >&2
		return 1
	fi
	return 0
}

compile_blood_obj() {
	local entry_path="$1"
	local name="$2"
	local blood_dir="$BUILD_DIR/blood"
	mkdir -p "$blood_dir" "$BLOOD_CACHE"

	require_tool "$BLOOD"
	if [ ! -f "$BLOOD_RUNTIME" ]; then
		echo "error: Blood runtime not found: $BLOOD_RUNTIME" >&2
		exit 1
	fi

	local staged
	staged="$(stage_blood_entry "$entry_path" "$name")"

	local ll_path="$blood_dir/${name}.ll"
	local obj_path="$blood_dir/${name}.o"
	local log_path="$blood_dir/${name}.log"
	rm -f "$ll_path" "$obj_path" "$log_path"

	set +e
	"$BLOOD" build --no-cache --no-color --build-dir "$blood_dir" --emit obj -o "$ll_path" "$staged" >"$log_path" 2>&1
	local rc=$?
	set -e

	if [ "$rc" -ne 0 ]; then
		echo "error: blood build failed for $name (exit $rc):" >&2
		cat "$log_path" >&2
		return 1
	fi

	if [ ! -f "$obj_path" ]; then
		echo "error: expected object file missing: $obj_path" >&2
		cat "$log_path" >&2
		return 1
	fi

	check_gap16_log "$log_path" "$name"
	printf '%s\n' "$obj_path"
}

link_blood_bin() {
	local obj_path="$1"
	local out_bin="$2"
	mkdir -p "$(dirname "$out_bin")"

	require_tool "$CC"
	local link_args=("$obj_path")
	if [ -f "$BUILD_DIR/libmarrow_platform.a" ]; then
		link_args+=("$BUILD_DIR/libmarrow_platform.a")
	fi
	link_args+=("$BLOOD_RUNTIME" -Wl,-z,muldefs -lSDL3 -lvulkan -lm -ldl -lpthread -pie -o "${out_bin}.tmp")
	"$CC" "${link_args[@]}"
	mv "${out_bin}.tmp" "$out_bin"
}

strip_blood_comments() {
	sed -E 's|//.*$||' "$1"
}

check_safety_boundary() {
	local native_file="$REPO_ROOT/src/marrow/backend/native.blood"
	local violations=0

	local dir file stripped
	for dir in "$REPO_ROOT/src" "$REPO_ROOT/examples" "$REPO_ROOT/tests"; do
		[ -d "$dir" ] || continue
		while IFS= read -r -d '' file; do
			if [ "$file" = "$native_file" ]; then
				continue
			fi
			stripped="$(strip_blood_comments "$file")"
			if printf '%s\n' "$stripped" | grep -Eq '@unsafe|\*const[[:space:]]|\*mut[[:space:]]'; then
				echo "error: @unsafe or raw pointer outside src/marrow/backend/native.blood: ${file#"$REPO_ROOT/"}" >&2
				violations=$((violations + 1))
			fi
		done < <(find "$dir" -type f -name '*.blood' -print0 | sort -z)
	done

	local mod_file="$REPO_ROOT/src/marrow/mod.blood"
	if [ -f "$mod_file" ]; then
		stripped="$(strip_blood_comments "$mod_file")"
		if printf '%s\n' "$stripped" | grep -Eq 'pub[[:space:]]+mod[[:space:]]+backend\b|pub[[:space:]]+use[[:space:]]+.*(backend|native|MarrowNative)'; then
			echo "error: src/marrow/mod.blood must not expose backend or native" >&2
			violations=$((violations + 1))
		fi
	fi

	for dir in "$REPO_ROOT/examples" "$REPO_ROOT/tests"; do
		[ -d "$dir" ] || continue
		while IFS= read -r -d '' file; do
			stripped="$(strip_blood_comments "$file")"
			if printf '%s\n' "$stripped" | grep -Eq '\b(MarrowNative|marrow\.backend|backend\.native)\b'; then
				echo "error: consumer references private backend module: ${file#"$REPO_ROOT/"}" >&2
				violations=$((violations + 1))
			fi
		done < <(find "$dir" -type f -name '*.blood' -print0 | sort -z)
	done

	if [ "$violations" -ne 0 ]; then
		echo "error: safety boundary check failed ($violations violation(s))" >&2
		return 1
	fi
	echo "safety: ok"
}

resolve_target_path() {
	local target="$1"
	if [ -f "$target" ]; then
		printf '%s\n' "$(cd "$(dirname "$target")" && pwd)/$(basename "$target")"
		return 0
	fi
	if [ -f "$REPO_ROOT/$target" ]; then
		printf '%s\n' "$REPO_ROOT/$target"
		return 0
	fi
	if [ -f "$REPO_ROOT/examples/${target}.blood" ]; then
		printf '%s\n' "$REPO_ROOT/examples/${target}.blood"
		return 0
	fi
	echo "error: target not found: $target" >&2
	return 1
}

cmd_check() {
	cmd_shaders
	build_native
	check_safety_boundary

	local checked=0
	if [ -f "$REPO_ROOT/src/marrow/mod.blood" ]; then
		local stage_dir="$BUILD_DIR/stage/src"
		mkdir -p "$stage_dir"
		local lib_check="$stage_dir/__marrow_lib_check.blood"
		cat >"$lib_check" <<'EOF'
mod marrow;
fn main() -> i32 {
    0
}
EOF
		compile_blood_obj "$lib_check" "__marrow_lib_check" >/dev/null
		echo "check: ok src/marrow"
		checked=$((checked + 1))
	fi

	shopt -s nullglob
	local entries=("$REPO_ROOT"/examples/*.blood "$REPO_ROOT"/tests/*_test.blood)
	shopt -u nullglob

	local entry name
	for entry in "${entries[@]}"; do
		name="$(basename "$entry" .blood)"
		compile_blood_obj "$entry" "$name" >/dev/null
		echo "check: ok ${entry#"$REPO_ROOT/"}"
		checked=$((checked + 1))
	done

	echo "check: ok ($checked Blood unit(s), 0 warnings)"
}

cmd_build() {
	cmd_shaders
	build_native

	local entries=()
	if [ "$#" -gt 0 ]; then
		local resolved
		resolved="$(resolve_target_path "$1")"
		entries+=("$resolved")
	else
		shopt -s nullglob
		entries=("$REPO_ROOT"/examples/*.blood)
		shopt -u nullglob
	fi

	if [ "${#entries[@]}" -eq 0 ]; then
		echo "build: no examples found"
		return 0
	fi

	local entry name obj bin
	for entry in "${entries[@]}"; do
		name="$(basename "$entry" .blood)"
		obj="$(compile_blood_obj "$entry" "$name")"
		bin="$BUILD_DIR/bin/$name"
		link_blood_bin "$obj" "$bin"
		echo "build: ok build/bin/$name"
	done
}

cmd_test() {
	local filter="${1:-}"
	cmd_shaders
	build_native

	shopt -s nullglob
	local tests=("$REPO_ROOT"/tests/*_test.blood)
	shopt -u nullglob

	if [ "${#tests[@]}" -eq 0 ]; then
		echo "test: no tests found"
		return 0
	fi

	local passed=0
	local failed=0
	local skipped=0
	local test_file name obj bin
	for test_file in "${tests[@]}"; do
		name="$(basename "$test_file" .blood)"
		if [ -n "$filter" ] && [[ "$name" != *"$filter"* ]]; then
			skipped=$((skipped + 1))
			continue
		fi
		obj="$(compile_blood_obj "$test_file" "$name")"
		bin="$BUILD_DIR/tests/$name"
		link_blood_bin "$obj" "$bin"
		echo "test: run $name"
		if MARROW_VK_VALIDATION=1 "$bin"; then
			echo "test: PASS $name"
			passed=$((passed + 1))
		else
			echo "test: FAIL $name" >&2
			failed=$((failed + 1))
		fi
	done

	echo "test: $passed passed, $failed failed, $skipped skipped"
	if [ "$failed" -ne 0 ]; then
		return 1
	fi
}

cmd_run() {
	if [ "$#" -lt 1 ]; then
		echo "error: run requires a target name or path" >&2
		usage >&2
		exit 1
	fi
	local target="$1"
	shift
	if [ "${1:-}" = "--" ]; then
		shift
	fi

	local resolved name bin
	resolved="$(resolve_target_path "$target")"
	cmd_build "$resolved"
	name="$(basename "$resolved" .blood)"
	bin="$BUILD_DIR/bin/$name"
	exec "$bin" "$@"
}

cmd_clean() {
	rm -rf "$BUILD_DIR"
	while IFS= read -r -d '' cache_dir; do
		rm -rf "$cache_dir"
	done < <(find "$REPO_ROOT" -name '.blood-cache' -type d -not -path "$REPO_ROOT/.git/*" -print0)
	echo "clean: ok"
}

main() {
	local cmd="${1:-help}"
	if [ "$#" -gt 0 ]; then
		shift
	fi

	case "$cmd" in
		shaders)
			cmd_shaders "$@"
			;;
		build)
			cmd_build "$@"
			;;
		check)
			cmd_check "$@"
			;;
		test)
			cmd_test "$@"
			;;
		run)
			cmd_run "$@"
			;;
		clean)
			cmd_clean "$@"
			;;
		help|-h|--help)
			usage
			;;
		*)
			echo "error: unknown command: $cmd" >&2
			usage >&2
			exit 1
			;;
	esac
}

main "$@"
