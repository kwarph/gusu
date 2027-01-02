#!/usr/bin/env bash
#
# Build a relocatable macOS package from an existing CMake build tree.
#
# The applications are built as .app bundles.  The script installs the build tree into a
# staging prefix, assembles each application as a self-contained bundle (gusu/QCW libraries and
# Qt frameworks in Contents/Frameworks, gusu plugins in Contents/lib/gusu/plugins, Qt plugins
# in Contents/PlugIns, resources in Contents/share), deploys Qt with macdeployqt, smoke-tests
# every bundle offscreen and creates a tar.gz.
#
# The package follows the architecture of the build. The Apple Silicon runner produces arm64;
# code signing and notarization are not implemented yet.
#
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd -- "$SCRIPT_DIR/.." && pwd)"

build_dir_arg="build/release"
output_dir_arg="dist"
qt_root_arg=""
macdeployqt_arg=""

usage() {
    cat <<'USAGE'
Usage: scripts/package-macos.sh [options]

Options:
  --build-dir DIR    Existing CMake build tree (default: build/release)
  --output-dir DIR   Directory for the .tar.gz (default: dist)
  --qt-root DIR      Qt installation root; defaults to QT_ROOT_DIR or the build's Qt6_DIR
  --macdeployqt PATH macdeployqt executable; defaults to PATH or the Qt root
  -h, --help         Show this help

The default build tree is relative to the repository root. Other relative paths are also
resolved against the repository root. Build a Release tree before running this script.
USAGE
}

die() {
    printf 'error: %s\n' "$*" >&2
    exit 1
}

note() {
    printf '==> %s\n' "$*"
}

absolute_path() {
    case "$1" in
        /*) printf '%s\n' "$1" ;;
        *) printf '%s/%s\n' "$ROOT_DIR" "$1" ;;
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
        --qt-root)
            (($# >= 2)) || die "--qt-root needs a value"
            qt_root_arg=$2
            shift 2
            ;;
        --macdeployqt)
            (($# >= 2)) || die "--macdeployqt needs a value"
            macdeployqt_arg=$2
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

[ "$(uname -s)" = "Darwin" ] || die "scripts/package-macos.sh must run on macOS"
[ -f "$build_dir/CMakeCache.txt" ] || die "no CMakeCache.txt in $build_dir; configure the build first"
for app in gusu_cpp gusu_rust gusu_python; do
    [ -d "$build_dir/bin/$app.app" ] || die "missing $build_dir/bin/$app.app; build the applications first"
done

version=$(sed -n 's/^[[:space:]]*VERSION[[:space:]]\{1,\}\([0-9][0-9.]*\).*/\1/p' "$ROOT_DIR/CMakeLists.txt" | head -n 1)
[ -n "$version" ] || die "could not read the project version from CMakeLists.txt"
arch=$(uname -m)
package_name="gusu-${version}-macOS-${arch}"
stage_parent="$build_dir/package/macos"
install_dir="$stage_parent/install"
stage_dir="$stage_parent/$package_name"
output_archive="$output_dir/$package_name.tar.gz"

# -----------------------------------------------------------------------------
# Locate Qt and macdeployqt

qt_root="$qt_root_arg"
if [ -z "$qt_root" ] && [ -n "${QT_ROOT_DIR:-}" ]; then
    qt_root="$QT_ROOT_DIR"
fi
if [ -z "$qt_root" ]; then
    qt6_dir=$(sed -n 's/^Qt6_DIR:PATH=//p' "$build_dir/CMakeCache.txt" | head -n 1)
    [ -n "$qt6_dir" ] || die "cannot find Qt6_DIR in $build_dir/CMakeCache.txt; pass --qt-root"
    qt_root=$(cd "$qt6_dir/../../.." 2>/dev/null && pwd) || die "cannot resolve the Qt root from $qt6_dir"
fi
[ -d "$qt_root" ] || die "Qt root does not exist: $qt_root"

qtpaths=""
for candidate in "$qt_root/bin/qtpaths6" "$qt_root/bin/qtpaths"; do
    if [ -x "$candidate" ]; then
        qtpaths="$candidate"
        break
    fi
done
qt_plugins_dir=""
qt_translations_dir=""
if [ -n "$qtpaths" ]; then
    qt_plugins_dir=$("$qtpaths" --query QT_INSTALL_PLUGINS 2>/dev/null || true)
    qt_translations_dir=$("$qtpaths" --query QT_INSTALL_TRANSLATIONS 2>/dev/null || true)
fi
if [ -z "$qt_plugins_dir" ]; then
    for candidate in "$qt_root/plugins" "$qt_root/share/qt6/plugins"; do
        if [ -d "$candidate" ]; then
            qt_plugins_dir="$candidate"
            break
        fi
    done
fi
if [ -z "$qt_translations_dir" ]; then
    for candidate in "$qt_root/translations" "$qt_root/share/qt6/translations"; do
        if [ -d "$candidate" ]; then
            qt_translations_dir="$candidate"
            break
        fi
    done
fi
[ -d "$qt_plugins_dir" ] || die "Qt plugin directory not found under $qt_root"
[ -d "$qt_translations_dir" ] || die "Qt translations directory not found under $qt_root"

macdeployqt_bin="$macdeployqt_arg"
if [ -z "$macdeployqt_bin" ] && [ -n "${MACDEPLOYQT:-}" ]; then
    macdeployqt_bin="$MACDEPLOYQT"
fi
if [ -z "$macdeployqt_bin" ]; then
    macdeployqt_bin=$(command -v macdeployqt || true)
fi
if [ -z "$macdeployqt_bin" ]; then
    for candidate in "$qt_root/bin/macdeployqt6" "$qt_root/bin/macdeployqt"; do
        if [ -x "$candidate" ]; then
            macdeployqt_bin="$candidate"
            break
        fi
    done
fi
[ -n "$macdeployqt_bin" ] && [ -x "$macdeployqt_bin" ] ||
    die "macdeployqt not found; pass --macdeployqt or --qt-root"

note "Qt root: $qt_root"
note "Qt plugins: $qt_plugins_dir"
note "macdeployqt: $macdeployqt_bin"

smoke_pids=()
cleanup() {
    if [ "${#smoke_pids[@]}" -gt 0 ]; then
        local pid
        for pid in "${smoke_pids[@]}"; do
            kill -- "$pid" 2>/dev/null || true
        done
    fi
}
trap cleanup EXIT

# -----------------------------------------------------------------------------
# Install and verify the staging prefix

rm -rf -- "$install_dir" "$stage_dir"
mkdir -p -- "$stage_parent"

note "Installing $build_dir into $install_dir"
cmake --install "$build_dir" --prefix "$install_dir"

for app in gusu_cpp gusu_rust gusu_python; do
    [ -x "$install_dir/bin/$app.app/Contents/MacOS/$app" ] ||
        die "install produced no bin/$app.app/Contents/MacOS/$app"
done
for lib in libgusucore libgusuhtmlview libqcommonworkbench libqcwdocking; do
    compgen -G "$install_dir/lib/${lib}*.dylib" >/dev/null ||
        die "install produced no $lib dylib"
done
for bucket in gusucommon gusucpp gusurust gusupython; do
    compgen -G "$install_dir/lib/gusu/plugins/$bucket/*.dylib" >/dev/null ||
        die "install produced no plugins for $bucket"
done
for directory in share/gusu/themes share/gusu/themes/ui share/gusu/translations share/doc/gusu; do
    [ -d "$install_dir/$directory" ] || die "install produced no $directory"
done

deploy_qt() {
    local bundle=$1
    "$macdeployqt_bin" "$bundle" -always-overwrite
}

mkdir -p -- "$stage_dir"

# -----------------------------------------------------------------------------
# Assemble self-contained app bundles

for app in gusu_cpp gusu_rust gusu_python; do
    case "$app" in
        gusu_cpp) profile_bucket=gusucpp ;;
        gusu_rust) profile_bucket=gusurust ;;
        gusu_python) profile_bucket=gusupython ;;
    esac

    app_bundle="$stage_dir/$app.app"
    note "Assembling $app.app"
    ditto "$install_dir/bin/$app.app" "$app_bundle"

    contents="$app_bundle/Contents"
    frameworks="$contents/Frameworks"
    mkdir -p -- "$frameworks" "$contents/lib/gusu/plugins" "$contents/share/gusu" "$contents/share/doc"

    # The gusu/QCW dylibs find each other and the Qt frameworks through Contents/Frameworks.
    for lib in "$install_dir"/lib/*.dylib; do
        [ -e "$lib" ] || continue
        cp -Pp "$lib" "$frameworks/"
    done

    for bucket in gusucommon "$profile_bucket"; do
        ditto "$install_dir/lib/gusu/plugins/$bucket" "$contents/lib/gusu/plugins/$bucket"
    done

    ditto "$install_dir/share/gusu/themes" "$contents/share/gusu/themes"
    ditto "$install_dir/share/gusu/translations" "$contents/share/gusu/translations"
    ditto "$install_dir/share/doc/gusu" "$contents/share/doc/gusu"

    for translation in "$qt_translations_dir"/qtbase_*.qm "$qt_translations_dir"/qt_*.qm; do
        [ -f "$translation" ] || continue
        cp -p "$translation" "$contents/share/gusu/translations/"
    done

    note "Deploying Qt into $app.app"
    deploy_qt "$app_bundle"

    # macdeployqt deploys the platform plugin linked by the bundle; the offscreen platform is
    # needed by headless smoke tests. Add any missing shared plugin and let macdeployqt rewrite
    # its dependencies on the second pass.
    added_plugin=0
    for relative in \
        platforms/libqcocoa.dylib \
        platforms/libqoffscreen.dylib \
        imageformats/libqjpeg.dylib \
        imageformats/libqsvg.dylib \
        iconengines/libqsvgicon.dylib; do
        if [ ! -f "$contents/PlugIns/$relative" ]; then
            source="$qt_plugins_dir/$relative"
            [ -f "$source" ] || die "$app: required Qt plugin is missing from Qt: $relative"
            mkdir -p -- "$(dirname -- "$contents/PlugIns/$relative")"
            cp -p "$source" "$contents/PlugIns/$relative"
            added_plugin=1
        fi
    done
    if [ "$added_plugin" -eq 1 ]; then
        deploy_qt "$app_bundle"
    fi

    # macdeployqt may leave a qt.conf with absolute build-machine paths. The bundle defaults
    # (Contents/PlugIns and Contents/Frameworks) are what the package uses.
    rm -f -- "$contents/Resources/qt.conf"

    # Validate the self-contained bundle before it reaches the archive.
    [ -f "$contents/Info.plist" ] || die "$app: bundle has no Info.plist"
    [ -f "$contents/Resources/gusu.icns" ] || die "$app: bundle has no gusu.icns"
    if ! compgen -G "$contents/Frameworks/QtCore.framework/QtCore" >/dev/null &&
       ! compgen -G "$contents/Frameworks/QtCore.framework/Versions/A/QtCore" >/dev/null; then
        die "$app: QtCore framework was not deployed"
    fi
    for lib in libgusucore libgusuhtmlview libqcommonworkbench libqcwdocking; do
        compgen -G "$contents/Frameworks/${lib}*.dylib" >/dev/null ||
            die "$app: bundle has no $lib dylib"
    done
    for bucket in gusucommon "$profile_bucket"; do
        compgen -G "$contents/lib/gusu/plugins/$bucket/*.dylib" >/dev/null ||
            die "$app: bundle has no plugins for $bucket"
    done
    for required in \
        Contents/PlugIns/platforms/libqcocoa.dylib \
        Contents/PlugIns/platforms/libqoffscreen.dylib \
        Contents/PlugIns/imageformats/libqjpeg.dylib \
        Contents/PlugIns/imageformats/libqsvg.dylib \
        Contents/PlugIns/iconengines/libqsvgicon.dylib \
        Contents/share/gusu/themes/ui \
        Contents/share/gusu/translations \
        Contents/share/doc/gusu/manual; do
        [ -e "$app_bundle/$required" ] || die "$app: bundle has no $required"
    done
    if [ -n "$(find "$contents/PlugIns" -maxdepth 1 -type f -print)" ]; then
        die "$app: unexpected Qt plugin file at the top of Contents/PlugIns"
    fi
done

# -----------------------------------------------------------------------------
# Smoke tests with the packaged Qt runtime

smoke_root="$stage_parent/smoke"
rm -rf -- "$smoke_root"
mkdir -p -- "$smoke_root"

for app in gusu_cpp gusu_rust gusu_python; do
    case "$app" in
        gusu_cpp) profile_bucket=gusucpp ;;
        gusu_rust) profile_bucket=gusurust ;;
        gusu_python) profile_bucket=gusupython ;;
    esac

    app_root="$smoke_root/$app"
    mkdir -p -- "$app_root/home" "$app_root/tmp"
    smoke_env=(
        env -u QT_PLUGIN_PATH -u QML2_IMPORT_PATH -u QML_IMPORT_PATH
            -u QT_QPA_PLATFORM_PLUGIN_PATH -u DYLD_LIBRARY_PATH -u DYLD_FRAMEWORK_PATH
            HOME="$app_root/home"
            CFFIXED_USER_HOME="$app_root/home"
            TMPDIR="$app_root/tmp"
            QT_QPA_PLATFORM=offscreen
    )
    binary="$stage_dir/$app.app/Contents/MacOS/$app"

    help_log="$app_root/help.log"
    if ! "${smoke_env[@]}" "$binary" --help >"$help_log" 2>&1; then
        sed 's/^/  /' "$help_log" >&2
        die "$app --help failed with the packaged bundle"
    fi

    workspace="gusu-macos-package-smoke-$$"
    start_log="$app_root/start.log"
    combined_log="$app_root/qcw-logs.txt"
    "${smoke_env[@]}" "$binary" --workspace "$workspace" >"$start_log" 2>&1 &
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
        if [ -d "$app_root/home/Library" ]; then
            find "$app_root/home/Library" -type f -name '*.log' -exec cat {} + >"$combined_log" 2>/dev/null || true
        fi
        if grep -Eq ',[[:space:]]+[1-9][0-9]* failed' "$combined_log" 2>/dev/null ||
           grep -Fq 'Errors occurred while loading plugins' "$combined_log" 2>/dev/null; then
            break
        fi
        if grep -Eq 'Loaded [1-9][0-9]* plugin\(s\) from .*gusucommon, 0 failed' "$combined_log" 2>/dev/null &&
           grep -Eq "Loaded [1-9][0-9]* plugin\\(s\\) from .*${profile_bucket}, 0 failed" "$combined_log" 2>/dev/null; then
            success=1
            break
        fi
        sleep 0.25
    done

    if [ "$success" -eq 1 ]; then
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
    smoke_pids=()
done

rm -rf -- "$smoke_root"

# -----------------------------------------------------------------------------
# Create the archive

mkdir -p -- "$output_dir"
rm -f -- "$output_archive"
note "Creating $output_archive"
COPYFILE_DISABLE=1 tar -C "$stage_parent" -czf "$output_archive" "$package_name"
note "Package ready: $output_archive"
