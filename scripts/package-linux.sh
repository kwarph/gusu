#!/usr/bin/env bash
#
# Build a relocatable Linux package from an existing CMake build tree.
#
# The build is installed into bin/, lib/ and share/ first.  The script then copies the Qt
# plugins and Qt runtime used by the build, bundles their non-system shared-library
# dependencies, rewrites RPATHs so every bundled library finds its siblings in lib/, writes
# bin/qt.conf and finally verifies the staged tree before creating a tar.gz.
#
# A build directory is required (default: build/release).  The Qt installation is taken from
# the build tree's generated Qt deployment support, then from QT_ROOT_DIR, then from PATH.
# patchelf is required.
#
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd -- "$SCRIPT_DIR/.." && pwd)"

build_dir_arg="build/release"
output_dir_arg="dist"
qtpaths_arg=""

usage() {
    cat <<'USAGE'
Usage: scripts/package-linux.sh [options]

Options:
  --build-dir DIR    Existing CMake build tree (default: build/release)
  --output-dir DIR   Directory for the .tar.gz (default: dist)
  --qtpaths PATH     Qt's qtpaths6 executable to use for plugin/translation paths
  -h, --help         Show this help

The default build tree is relative to the repository root.  Other relative paths are also
resolved against the repository root.  Build a Release tree before running this script.
USAGE
}

die() {
    printf 'error: %s\n' "$*" >&2
    exit 1
}

warn() {
    printf 'warning: %s\n' "$*" >&2
}

note() {
    printf '==> %s\n' "$*"
}

absolute_path() {
    case "$1" in
        /*) printf '%s\n' "$1" ;;
        *) printf '%s\n' "$ROOT_DIR/$1" ;;
    esac
}

while (($# > 0)); do
    case "$1" in
        --build-dir)
            (($# >= 2)) || die "--build-dir needs a value"
            build_dir_arg=$2
            shift 2
            ;;
        --output-dir)
            (($# >= 2)) || die "--output-dir needs a value"
            output_dir_arg=$2
            shift 2
            ;;
        --qtpaths)
            (($# >= 2)) || die "--qtpaths needs a value"
            qtpaths_arg=$2
            shift 2
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            die "unknown argument: $1 (use --help)"
            ;;
    esac
done

build_dir=$(absolute_path "$build_dir_arg")
output_dir=$(absolute_path "$output_dir_arg")
output_archive=""

# The archive is cleaned up on failure, but a successfully built stage is kept for inspection.
cleanup_paths=()
smoke_pids=()
cleanup() {
    if ((${#smoke_pids[@]} > 0)); then
        local pid
        for pid in "${smoke_pids[@]}"; do
            kill -- "$pid" 2>/dev/null || true
        done
    fi
    if ((${#cleanup_paths[@]} > 0)); then
        rm -rf -- "${cleanup_paths[@]}"
    fi
}
trap cleanup EXIT

# Kept out of the package: system C/C++ runtime and graphics/driver stack.  The target
# desktop is expected to provide these.  Every other shared library dependency is bundled.
SYSTEM_LIB_PATTERNS=(
    '^linux-vdso\.so'
    '^ld-linux.*\.so'
    '^libc\.so'
    '^libm\.so'
    '^libdl\.so'
    '^libpthread\.so'
    '^librt\.so'
    '^libresolv\.so'
    '^libutil\.so'
    '^libnsl\.so'
    '^libanl\.so'
    '^libBrokenLocale\.so'
    '^libgcc_s\.so'
    '^libstdc\+\+\.so'
    '^libgomp\.so'
    '^libatomic\.so'
    '^libGL\.so'
    '^libGLX\.so'
    '^libGLdispatch\.so'
    '^libOpenGL\.so'
    '^libEGL\.so'
    '^libGLESv2\.so'
    '^libvulkan\.so'
    '^libdrm\.so'
    '^libgbm\.so'
    '^libglapi\.so'
)

is_system_lib() {
    local name=$1 pattern
    for pattern in "${SYSTEM_LIB_PATTERNS[@]}"; do
        if [[ $name =~ $pattern ]]; then
            return 0
        fi
    done
    return 1
}

is_elf() {
    [ -f "$1" ] || return 1
    local magic
    magic=$(head -c 4 -- "$1" 2>/dev/null | od -An -tx1 | tr -d ' \n') || return 1
    [ "$magic" = "7f454c46" ]
}

[ -f "$build_dir/CMakeCache.txt" ] || die "no CMakeCache.txt in $build_dir; configure the build first"
[ -f "$build_dir/bin/gusu_cpp" ] || die "missing $build_dir/bin/gusu_cpp; build the applications first"
[ -f "$build_dir/bin/gusu_rust" ] || die "missing $build_dir/bin/gusu_rust; build the applications first"
[ -f "$build_dir/bin/gusu_python" ] || die "missing $build_dir/bin/gusu_python; build the applications first"

version=$(sed -n 's/^[[:space:]]*VERSION[[:space:]]\{1,\}\([0-9][0-9.]*\).*/\1/p' "$ROOT_DIR/CMakeLists.txt" | head -n 1)
[ -n "$version" ] || die "could not read the project version from CMakeLists.txt"
arch=$(uname -m)
package_name="gusu-${version}-Linux-${arch}"
stage_parent="$build_dir/package/linux"
stage_dir="$stage_parent/$package_name"
output_archive="$output_dir/$package_name.tar.gz"

PATCHELF_BIN=${PATCHELF:-}
if [ -n "$PATCHELF_BIN" ]; then
    [ -x "$PATCHELF_BIN" ] || die "PATCHELF is not executable: $PATCHELF_BIN"
else
    PATCHELF_BIN=$(command -v patchelf || true)
    [ -n "$PATCHELF_BIN" ] || die "patchelf is required (install it, or set PATCHELF to its path)"
fi

find_qtpaths() {
    if [ -n "$qtpaths_arg" ]; then
        [ -x "$qtpaths_arg" ] || die "--qtpaths is not executable: $qtpaths_arg"
        printf '%s\n' "$qtpaths_arg"
        return 0
    fi

    local deploy_support="$build_dir/.qt/QtDeploySupport.cmake"
    if [ -f "$deploy_support" ]; then
        local candidate
        candidate=$(sed -n 's/^set(__QT_DEPLOY_TARGET_QT_PATHS_PATH "\(.*\)")$/\1/p' "$deploy_support" | head -n 1)
        if [ -n "$candidate" ] && [ -x "$candidate" ]; then
            printf '%s\n' "$candidate"
            return 0
        fi
    fi

    if [ -n "${QT_ROOT_DIR:-}" ]; then
        local candidate
        for candidate in \
            "$QT_ROOT_DIR/bin/qtpaths6" \
            "$QT_ROOT_DIR/bin/qtpaths" \
            "$QT_ROOT_DIR/libexec/qtpaths6" \
            "$QT_ROOT_DIR/libexec/qtpaths"; do
            if [ -x "$candidate" ]; then
                printf '%s\n' "$candidate"
                return 0
            fi
        done
    fi

    local candidate
    for candidate in qtpaths6 qtpaths; do
        if command -v "$candidate" >/dev/null 2>&1; then
            command -v "$candidate"
            return 0
        fi
    done

    die "could not find qtpaths6. Use --qtpaths, set QT_ROOT_DIR, or make the build's Qt available in PATH"
}

qtpaths=$(find_qtpaths)
qt_version=$("$qtpaths" --query QT_VERSION 2>/dev/null || true)
[ -n "$qt_version" ] || qt_version="unknown"
qt_libs_dir=$("$qtpaths" --query QT_INSTALL_LIBS 2>/dev/null) || die "failed to query Qt library directory"
qt_plugins_dir=$("$qtpaths" --query QT_INSTALL_PLUGINS 2>/dev/null) || die "failed to query Qt plugin directory"
qt_translations_dir=$("$qtpaths" --query QT_INSTALL_TRANSLATIONS 2>/dev/null) || die "failed to query Qt translation directory"
[ -d "$qt_libs_dir" ] || die "Qt library directory does not exist: $qt_libs_dir"
[ -d "$qt_plugins_dir" ] || die "Qt plugin directory does not exist: $qt_plugins_dir"
[ -d "$qt_translations_dir" ] || die "Qt translation directory does not exist: $qt_translations_dir"
note "Qt $qt_version ($qtpaths)"
note "Qt plugins: $qt_plugins_dir"

note "Installing $build_dir into $stage_dir"
rm -rf -- "$stage_dir"
mkdir -p -- "$stage_parent"
cmake --install "$build_dir" --prefix "$stage_dir"
[ -x "$stage_dir/bin/gusu_cpp" ] || die "install produced no bin/gusu_cpp"
[ -x "$stage_dir/bin/gusu_rust" ] || die "install produced no bin/gusu_rust"
[ -x "$stage_dir/bin/gusu_python" ] || die "install produced no bin/gusu_python"

# The package must not rely on an installed QCW.
for qcw_lib in libqcommonworkbench libqcwdocking; do
    if ! compgen -G "$stage_dir/lib/${qcw_lib}.so*" >/dev/null; then
        die "$qcw_lib was not installed; the package must be built with the bundled QCW"
    fi
done

qt_plugin_dir="$stage_dir/lib/qt6/plugins"
mkdir -p -- "$qt_plugin_dir"

plugin_dependencies_resolvable() {
    local output
    output=$(env -u LD_LIBRARY_PATH LC_ALL=C LD_LIBRARY_PATH="$qt_libs_dir" ldd "$1" 2>/dev/null || true)
    [[ "$output" != *"not found"* ]]
}

copy_qt_plugin() {
    local relative=$1
    local optional=${2:-no}
    local source="$qt_plugins_dir/$relative"
    [ -f "$source" ] || return 0

    if [ "$optional" = "yes" ] && ! plugin_dependencies_resolvable "$source"; then
        warn "skipping optional Qt plugin $relative (unresolved dependencies)"
        return 0
    fi

    local destination="$qt_plugin_dir/$relative"
    mkdir -p -- "$(dirname -- "$destination")"
    install -m 0755 -- "$source" "$destination"
}

copy_qt_plugins() {
    local relative
    local source
    local directory
    local filename

    for relative in \
        platforms/libqxcb.so \
        platforms/libqoffscreen.so \
        platforms/libqminimal.so; do
        copy_qt_plugin "$relative"
    done
    copy_qt_plugin platforms/libqwayland.so yes

    shopt -s nullglob
    for source in "$qt_plugins_dir"/imageformats/libq*.so; do
        filename=${source##*/}
        # Qt PDF pulls in QtPdf and QtNetwork, which the IDE does not use.  Common image
        # formats (including PNG and JPEG) remain available.
        [ "$filename" = "libqpdf.so" ] && continue
        if [ "$filename" = "libqjpeg.so" ] || [ "$filename" = "libqsvg.so" ]; then
            copy_qt_plugin "imageformats/$filename"
        else
            copy_qt_plugin "imageformats/$filename" yes
        fi
    done
    for source in "$qt_plugins_dir"/iconengines/libq*.so; do
        filename=${source##*/}
        if [ "$filename" = "libqsvgicon.so" ]; then
            copy_qt_plugin "iconengines/$filename"
        else
            copy_qt_plugin "iconengines/$filename" yes
        fi
    done
    for source in "$qt_plugins_dir"/xcbglintegrations/libq*.so; do
        filename=${source##*/}
        copy_qt_plugin "xcbglintegrations/$filename" yes
    done
    for directory in "$qt_plugins_dir"/wayland-*; do
        [ -d "$directory" ] || continue
        relative=${directory##*/}
        for source in "$directory"/*.so; do
            filename=${source##*/}
            copy_qt_plugin "$relative/$filename" yes
        done
    done
    shopt -u nullglob

    # Keep the common input-method bridges so text input can work on a desktop that provides
    # IBus or Fcitx.  They are optional because a Qt build may not ship them and their client
    # libraries may not be installed on the packaging host.
    for filename in \
        libcomposeplatforminputcontextplugin.so \
        libibusplatforminputcontextplugin.so \
        libfcitx5platforminputcontextplugin.so; do
        copy_qt_plugin "platforminputcontexts/$filename" yes
    done

    local required_plugin
    for required_plugin in \
        platforms/libqxcb.so \
        platforms/libqoffscreen.so \
        imageformats/libqjpeg.so \
        imageformats/libqsvg.so \
        iconengines/libqsvgicon.so; do
        if [ ! -f "$qt_plugin_dir/$required_plugin" ]; then
            die "required Qt plugin is missing from $qt_plugins_dir: $required_plugin"
        fi
    done
}

copy_qt_translations() {
    local translations_destination="$stage_dir/share/gusu/translations"
    local source
    local filename
    local count=0

    mkdir -p -- "$translations_destination"
    shopt -s nullglob
    local files=("$qt_translations_dir"/qtbase_*.qm "$qt_translations_dir"/qt_*.qm)
    shopt -u nullglob
    if ((${#files[@]} > 0)); then
        for source in "${files[@]}"; do
            [ -f "$source" ] || continue
            filename=${source##*/}
            install -m 0644 -- "$source" "$translations_destination/$filename"
            count=$((count + 1))
        done
    fi
    if [ "$count" -eq 0 ]; then
        warn "no Qt translations found in $qt_translations_dir"
    fi
}

copy_runtime_dependencies() {
    local files_to_scan=()
    local file
    local index=0
    local ldd_output
    local dep_line
    local dep_path
    local dep_name
    local destination

    while IFS= read -r -d '' file; do
        if is_elf "$file"; then
            files_to_scan+=("$file")
        fi
    done < <(find "$stage_dir" -type f -print0)

    while ((index < ${#files_to_scan[@]})); do
        file=${files_to_scan[$index]}
        index=$((index + 1))
        [ -f "$file" ] || continue

        ldd_output=$(env -u LD_LIBRARY_PATH LC_ALL=C LD_LIBRARY_PATH="$stage_dir/lib:$qt_libs_dir" ldd "$file" 2>/dev/null || true)
        while IFS= read -r dep_line; do
            [[ "$dep_line" == *"=>"* ]] || continue
            if [[ "$dep_line" == *"=> not found"* ]]; then
                dep_name=$(awk '{print $1}' <<< "$dep_line")
                die "missing dependency $dep_name of $file"
            fi
            dep_path=$(awk '{print $3}' <<< "$dep_line")
            [ -n "$dep_path" ] || continue
            dep_name=${dep_path##*/}
            is_system_lib "$dep_name" && continue

            destination="$stage_dir/lib/$dep_name"
            if [ -e "$destination" ] || [ -L "$destination" ]; then
                continue
            fi
            [ -f "$dep_path" ] || die "dependency $dep_name of $file is not a regular file: $dep_path"
            install -m 0755 -- "$dep_path" "$destination"
            files_to_scan+=("$destination")
        done <<< "$ldd_output"
    done
}

patch_rpaths() {
    local file
    while IFS= read -r -d '' file; do
        is_elf "$file" || continue
        chmod u+w -- "$file"
        "$PATCHELF_BIN" --set-rpath '$ORIGIN' "$file"
    done < <(find "$stage_dir/lib" -maxdepth 1 -type f \( -name '*.so' -o -name '*.so.*' \) -print0)

    while IFS= read -r -d '' file; do
        is_elf "$file" || continue
        chmod u+w -- "$file"
        "$PATCHELF_BIN" --set-rpath '$ORIGIN/../../..' "$file"
    done < <(find "$stage_dir/lib/gusu/plugins" "$stage_dir/lib/qt6/plugins" -type f \( -name '*.so' -o -name '*.so.*' \) -print0)
}

write_qt_conf() {
    cat > "$stage_dir/bin/qt.conf" <<'QT_CONF'
[Paths]
Prefix = ..
Libraries = lib
Plugins = lib/qt6/plugins
Translations = share/gusu/translations
QT_CONF
}

validate_package() {
    local app
    local bucket
    local stale
    local file
    local output
    local line
    local dep_path
    local dep_name
    local link
    local target
    local resolved

    for app in gusu_cpp gusu_rust gusu_python; do
        [ -x "$stage_dir/bin/$app" ] || die "missing executable bin/$app"
    done
    for lib in libgusucore libgusuhtmlview libqcommonworkbench libqcwdocking; do
        if ! compgen -G "$stage_dir/lib/${lib}.so*" >/dev/null; then
            die "missing shared library: $lib"
        fi
    done
    if ! compgen -G "$stage_dir/lib/libQt6Core.so*" >/dev/null; then
        die "missing Qt runtime in lib/"
    fi
    for bucket in gusucommon gusucpp gusurust gusupython; do
        if ! compgen -G "$stage_dir/lib/gusu/plugins/$bucket/*.so" >/dev/null; then
            die "missing gusu plugins in lib/gusu/plugins/$bucket"
        fi
    done
    for required in \
        bin/qt.conf \
        lib/qt6/plugins/platforms/libqxcb.so \
        lib/qt6/plugins/platforms/libqoffscreen.so \
        lib/qt6/plugins/imageformats/libqjpeg.so \
        lib/qt6/plugins/imageformats/libqsvg.so \
        lib/qt6/plugins/iconengines/libqsvgicon.so; do
        [ -f "$stage_dir/$required" ] || die "missing required package file: $required"
    done
    for directory in \
        share/gusu/themes \
        share/gusu/themes/ui \
        share/gusu/themes/editor \
        share/gusu/translations; do
        [ -d "$stage_dir/$directory" ] || die "missing required directory: $directory"
    done
    if ! compgen -G "$stage_dir/share/gusu/themes/ui/*" >/dev/null; then
        die "share/gusu/themes/ui is empty"
    fi
    if ! compgen -G "$stage_dir/share/gusu/themes/editor/*" >/dev/null; then
        die "share/gusu/themes/editor is empty"
    fi
    if ! compgen -G "$stage_dir/share/gusu/translations/*.qm" >/dev/null; then
        die "share/gusu/translations has no .qm files"
    fi

    for stale in \
        plugins \
        bin/plugins \
        bin/rust \
        bin/themes \
        bin/translations; do
        if [ -e "$stage_dir/$stale" ]; then
            die "stale layout path exists: $stale"
        fi
    done
    if compgen -G "$stage_dir/bin/libQt6*.so*" >/dev/null; then
        die "Qt libraries must not be installed in bin/"
    fi

    grep -qx 'Prefix = ..' "$stage_dir/bin/qt.conf" || die "bin/qt.conf has no Prefix"
    grep -qx 'Libraries = lib' "$stage_dir/bin/qt.conf" || die "bin/qt.conf has no Libraries path"
    grep -qx 'Plugins = lib/qt6/plugins' "$stage_dir/bin/qt.conf" || die "bin/qt.conf has no Plugins path"
    grep -qx 'Translations = share/gusu/translations' "$stage_dir/bin/qt.conf" || die "bin/qt.conf has no Translations path"

    while IFS= read -r -d '' link; do
        target=$(readlink -- "$link")
        case "$target" in
            /*) die "absolute symlink in package: ${link#"$stage_dir"/} -> $target" ;;
        esac
        resolved=$(cd -- "$(dirname -- "$link")" && realpath -m -- "$target")
        case "$resolved" in
            "$stage_dir"/*) ;;
            *) die "symlink escapes the package: ${link#"$stage_dir"/} -> $target" ;;
        esac
    done < <(find "$stage_dir" -type l -print0)

    while IFS= read -r -d '' file; do
        is_elf "$file" || continue
        output=$(env -u LD_LIBRARY_PATH -u LD_PRELOAD LC_ALL=C ldd "$file" 2>&1 || true)
        while IFS= read -r line; do
            if [[ "$line" == *"not found"* ]]; then
                die "unresolved dependency in ${file#"$stage_dir"/}: $line"
            fi
            [[ "$line" == *"=>"* ]] || continue
            dep_path=$(awk '{print $3}' <<< "$line")
            [ -n "$dep_path" ] || continue
            case "$dep_path" in
                "$stage_dir"/*) continue ;;
            esac
            dep_name=${dep_path##*/}
            if ! is_system_lib "$dep_name"; then
                die "non-system dependency outside package: ${file#"$stage_dir"/} -> $dep_path"
            fi
        done <<< "$output"
    done < <(find "$stage_dir/bin" "$stage_dir/lib" -type f -print0)
}

smoke_test() {
    local smoke_dir
    smoke_dir=$(mktemp -d "${TMPDIR:-/tmp}/gusu-package-smoke.XXXXXX")
    cleanup_paths+=("$smoke_dir")

    local app
    local profile_bucket
    local app_root
    local log
    local workspace
    local start_log
    local combined_log
    local pid
    local success
    local process_gone
    local app_exit
    local deadline
    local -a smoke_env

    for app in gusu_cpp gusu_rust gusu_python; do
        case "$app" in
            gusu_cpp) profile_bucket="gusucpp" ;;
            gusu_rust) profile_bucket="gusurust" ;;
            gusu_python) profile_bucket="gusupython" ;;
            *) die "unknown application: $app" ;;
        esac

        app_root="$smoke_dir/$app"
        mkdir -p -- "$app_root"/{home,config,cache,data,state,runtime}
        chmod 700 -- "$app_root/runtime"
        smoke_env=(
            env -u QT_PLUGIN_PATH -u QML2_IMPORT_PATH -u QML_IMPORT_PATH
                -u QT_QPA_PLATFORM_PLUGIN_PATH -u LD_LIBRARY_PATH -u LD_PRELOAD
                HOME="$app_root/home"
                XDG_CONFIG_HOME="$app_root/config"
                XDG_CACHE_HOME="$app_root/cache"
                XDG_DATA_HOME="$app_root/data"
                XDG_STATE_HOME="$app_root/state"
                XDG_RUNTIME_DIR="$app_root/runtime"
                QT_QPA_PLATFORM=offscreen
        )

        log="$app_root/help.log"
        if ! "${smoke_env[@]}" timeout --kill-after=2 15 "$stage_dir/bin/$app" --help >"$log" 2>&1; then
            sed 's/^/  /' "$log" >&2
            die "$app --help failed with the packaged runtime"
        fi

        # --help stops before the plugin loader and before a workspace is chosen.  Start a
        # throw-away workspace instead, wait for the loader to report both buckets as loaded,
        # and require the process to remain in its event loop.  All XDG roots are temporary.
        workspace="gusu-package-smoke-$$"
        start_log="$app_root/start.log"
        combined_log="$app_root/qcw-logs.txt"
        "${smoke_env[@]}" "$stage_dir/bin/$app" --workspace "$workspace" >"$start_log" 2>&1 &
        pid=$!
        smoke_pids+=("$pid")
        success=0
        process_gone=0
        app_exit=0
        deadline=$((SECONDS + 20))
        : > "$combined_log"

        while ((SECONDS < deadline)); do
            if ! kill -0 "$pid" 2>/dev/null; then
                if wait "$pid"; then
                    app_exit=0
                else
                    app_exit=$?
                fi
                process_gone=1
                break
            fi

            : > "$combined_log"
            if [ -d "$app_root/data" ]; then
                find "$app_root/data" -type f -name '*.log' -exec cat {} + >"$combined_log" 2>/dev/null || true
            fi

            if grep -Eq ',[[:space:]]+[1-9][0-9]* failed' "$combined_log" 2>/dev/null                     || grep -Fq 'Errors occurred while loading plugins' "$combined_log" 2>/dev/null; then
                break
            fi

            if grep -Eq 'Loaded [1-9][0-9]* plugin\(s\) from .*gusucommon, 0 failed' "$combined_log" 2>/dev/null \
                    && grep -Eq "Loaded [1-9][0-9]* plugin\\(s\\) from .*${profile_bucket}, 0 failed" "$combined_log" 2>/dev/null; then
                success=1
                break
            fi
            sleep 0.25
        done

        if [ "$success" -eq 1 ]; then
            # A plugin load failure may leave a modal dialog, and a missing window creator may
            # terminate the process right after loading.  Require it to still be running.
            sleep 0.75
            if ! kill -0 "$pid" 2>/dev/null; then
                if wait "$pid"; then
                    app_exit=0
                else
                    app_exit=$?
                fi
                process_gone=1
                success=0
            fi
        fi

        if [ "$success" -ne 1 ]; then
            kill -- "$pid" 2>/dev/null || true
            sleep 0.5
            kill -9 -- "$pid" 2>/dev/null || true
            wait "$pid" 2>/dev/null || true
            if [ -s "$combined_log" ]; then
                printf '  Qcw log:\n' >&2
                sed 's/^/  /' "$combined_log" >&2
            fi
            if [ -s "$start_log" ]; then
                printf '  Process output:\n' >&2
                sed 's/^/  /' "$start_log" >&2
            fi
            if [ "$process_gone" -eq 1 ]; then
                die "$app exited before loading its plugin buckets (exit $app_exit)"
            fi
            die "$app did not report gusucommon and $profile_bucket plugins loaded"
        fi

        kill -- "$pid" 2>/dev/null || true
        sleep 0.5
        kill -9 -- "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true
    done

    rm -rf -- "$smoke_dir"
    cleanup_paths=("${cleanup_paths[@]:0:${#cleanup_paths[@]}-1}")
}

note "Deploying Qt plugins and translations"
copy_qt_plugins
copy_qt_translations
note "Collecting runtime dependencies"
copy_runtime_dependencies
note "Writing package RPATHs"
patch_rpaths
write_qt_conf

note "Validating package"
validate_package
note "Running packaged smoke tests (offscreen)"
smoke_test

mkdir -p -- "$output_dir"
rm -f -- "$output_archive"
note "Creating $output_archive"
tar -C "$stage_parent" -czf "$output_archive" "$package_name"
note "Package ready: $output_archive"
