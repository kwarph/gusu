[CmdletBinding()]
param(
    [string]$BuildDir = "build/release",
    [string]$OutputDir = "dist",
    [string]$Config = "Release",
    [string]$QtBin = ""
)

# Build a relocatable Windows package from an existing CMake build tree.
#
# On Windows the Qt/gusu/QCW DLLs must live next to the executables: the Windows loader does
# not search lib/ for an executable's import table, and qt.conf does not affect that lookup.
# windeployqt therefore deploys Qt DLLs into bin/; the gusu plugin buckets and Qt plugins stay
# under lib/.  An MSVC Release package also copies the Visual C++ runtime DLLs from the Visual
# Studio redistributable folder into bin/ (app-local deployment), so no VC redistributable
# installer is shipped or required.  The script also writes bin/qt.conf and verifies the staged
# tree before zipping.

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$rootDir = (Resolve-Path (Join-Path $scriptDir "..")).Path

# Must match the organization name passed by apps/gusu_cpp and apps/gusu_rust to
# QcwWorkbench::initialize().  Qt's native QSettings and QStandardPaths use it below
# %APPDATA%, %LOCALAPPDATA% and HKCU\Software.
$gusuOrganization = "gusu"

function Fail {
    param([string]$Message)
    Write-Host "error: $Message" -ForegroundColor Red
    exit 1
}

function Note {
    param([string]$Message)
    Write-Host "==> $Message"
}

function Warn {
    param([string]$Message)
    Write-Host "warning: $Message" -ForegroundColor Yellow
}

function Resolve-RepoPath {
    param([string]$Path)
    if ([System.IO.Path]::IsPathRooted($Path)) {
        return [System.IO.Path]::GetFullPath($Path)
    }
    return [System.IO.Path]::GetFullPath((Join-Path $rootDir $Path))
}

function Get-ProjectVersion {
    $cmakeFile = Join-Path $rootDir "CMakeLists.txt"
    $contents = Get-Content -Raw -LiteralPath $cmakeFile
    $contents = $contents.Replace("`r`n", "`n")
    $match = [regex]::Match($contents, '(?m)^[ \t]*VERSION[ \t]+([0-9]+(?:\.[0-9]+)+)[ \t]*$')
    if (-not $match.Success) {
        Fail "could not read the project version from CMakeLists.txt"
    }
    return $match.Groups[1].Value
}

function Get-PackageArchitecture {
    $raw = $env:PROCESSOR_ARCHITECTURE
    if ($env:PROCESSOR_ARCHITEW6432) {
        $raw = $env:PROCESSOR_ARCHITEW6432
    }
    switch ($raw) {
        "AMD64" { return "x86_64" }
        "ARM64" { return "arm64" }
        "x86" { return "x86" }
        default {
            if ($raw) {
                return $raw.ToLowerInvariant()
            }
            return "unknown"
        }
    }
}

function Resolve-MsvcCrtDirectory {
    param(
        [string]$Architecture
    )

    $redistArch = switch ($Architecture) {
        "x86_64" { "x64" }
        "arm64" { "arm64" }
        "x86" { "x86" }
        default { $Architecture.ToLowerInvariant() }
    }

    # A Visual Studio developer environment sets VCToolsRedistDir; VCINSTALLDIR is the
    # fallback for environments that only export the install root.
    $roots = @()
    if ($env:VCToolsRedistDir) {
        $roots += (Resolve-RepoPath $env:VCToolsRedistDir)
    }
    if ($env:VCINSTALLDIR) {
        $roots += (Join-Path $env:VCINSTALLDIR "Redist\MSVC")
    }

    $candidates = @()
    foreach ($root in $roots) {
        if (-not (Test-Path -LiteralPath $root -PathType Container)) {
            continue
        }
        $candidates += (Join-Path $root $redistArch)
        foreach ($versionDirectory in @(Get-ChildItem -LiteralPath $root -Directory -ErrorAction SilentlyContinue |
            Sort-Object Name -Descending)) {
            $candidates += (Join-Path $versionDirectory.FullName $redistArch)
        }
    }

    $visited = @{}
    foreach ($archDirectory in $candidates) {
        if (-not (Test-Path -LiteralPath $archDirectory -PathType Container)) {
            continue
        }
        $fullArch = [System.IO.Path]::GetFullPath($archDirectory)
        if ($visited.ContainsKey($fullArch)) {
            continue
        }
        $visited[$fullArch] = $true
        $crtDirectories = @(Get-ChildItem -LiteralPath $fullArch -Directory -Filter "Microsoft.VC*.CRT" -ErrorAction SilentlyContinue |
            Sort-Object Name -Descending)
        foreach ($crtDirectory in $crtDirectories) {
            if (Test-Path -LiteralPath (Join-Path $crtDirectory.FullName "vcruntime140.dll") -PathType Leaf) {
                return $crtDirectory.FullName
            }
        }
    }

    # Last resort for a shell that did not run vcvars: ask Visual Studio where it is installed.
    $vswhere = $null
    if (${env:ProgramFiles(x86)}) {
        $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    }
    if ($null -ne $vswhere -and (Test-Path -LiteralPath $vswhere -PathType Leaf)) {
        $installations = @(& $vswhere -all -products * -property installationPath 2>$null)
        foreach ($installation in $installations) {
            $redistRoot = Join-Path $installation "VC\Redist\MSVC"
            if (-not (Test-Path -LiteralPath $redistRoot -PathType Container)) {
                continue
            }
            foreach ($versionDirectory in @(Get-ChildItem -LiteralPath $redistRoot -Directory -ErrorAction SilentlyContinue |
                Sort-Object Name -Descending)) {
                $archDirectory = Join-Path $versionDirectory.FullName $redistArch
                if (-not (Test-Path -LiteralPath $archDirectory -PathType Container)) {
                    continue
                }
                $crtDirectories = @(Get-ChildItem -LiteralPath $archDirectory -Directory -Filter "Microsoft.VC*.CRT" -ErrorAction SilentlyContinue |
                    Sort-Object Name -Descending)
                foreach ($crtDirectory in $crtDirectories) {
                    if (Test-Path -LiteralPath (Join-Path $crtDirectory.FullName "vcruntime140.dll") -PathType Leaf) {
                        return $crtDirectory.FullName
                    }
                }
            }
        }
    }

    Fail "could not find the Visual C++ runtime DLLs ($redistArch\Microsoft.VC*.CRT). Run the packaging from a Visual Studio developer environment and make sure the MSVC redistributable component is installed."
}

function Find-WindeployQt {
    param(
        [string]$QtBinPath,
        [string]$BuildPath
    )

    if ($QtBinPath) {
        $bin = Resolve-RepoPath $QtBinPath
        foreach ($name in @("windeployqt6.exe", "windeployqt.exe")) {
            $candidate = Join-Path $bin $name
            if (Test-Path -LiteralPath $candidate -PathType Leaf) {
                return $candidate
            }
        }
        Fail "no windeployqt6.exe or windeployqt.exe found in $bin"
    }

    $deploySupport = Join-Path $BuildPath ".qt\QtDeploySupport.cmake"
    if (Test-Path -LiteralPath $deploySupport -PathType Leaf) {
        $text = Get-Content -Raw -LiteralPath $deploySupport
        $match = [regex]::Match($text, '(?m)^set\(__QT_DEPLOY_TARGET_QT_PATHS_PATH "([^"]+)"\)\s*$')
        if ($match.Success -and $match.Groups[1].Value) {
            $directory = Split-Path -Parent $match.Groups[1].Value
            foreach ($name in @("windeployqt6.exe", "windeployqt.exe")) {
                $candidate = Join-Path $directory $name
                if (Test-Path -LiteralPath $candidate -PathType Leaf) {
                    return $candidate
                }
            }
        }
    }

    if ($env:QT_ROOT_DIR) {
        $qtBinDir = Join-Path $env:QT_ROOT_DIR "bin"
        foreach ($name in @("windeployqt6.exe", "windeployqt.exe")) {
            $candidate = Join-Path $qtBinDir $name
            if (Test-Path -LiteralPath $candidate -PathType Leaf) {
                return $candidate
            }
        }
    }

    foreach ($name in @("windeployqt6.exe", "windeployqt.exe")) {
        $command = Get-Command $name -ErrorAction SilentlyContinue
        if ($null -ne $command -and $null -ne $command.Source) {
            return $command.Source
        }
    }

    Fail "could not find windeployqt6.exe. Pass -QtBin or make the build's Qt available in PATH."
}

function Assert-File {
    param(
        [string]$Path,
        [string]$Description
    )
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        Fail "missing $Description`: $Path"
    }
}

function Assert-Directory {
    param(
        [string]$Path,
        [string]$Description
    )
    if (-not (Test-Path -LiteralPath $Path -PathType Container)) {
        Fail "missing $Description`: $Path"
    }
}

function Assert-FilePattern {
    param(
        [string]$Directory,
        [string]$Filter,
        [string]$Description
    )
    $items = @(Get-ChildItem -LiteralPath $Directory -Filter $Filter -File -Recurse -ErrorAction SilentlyContinue)
    if ($items.Count -eq 0) {
        Fail "missing $Description in $Directory"
    }
}

function Show-File {
    param([string]$Path)
    if (Test-Path -LiteralPath $Path -PathType Leaf) {
        Get-Content -LiteralPath $Path | ForEach-Object { Write-Host "  $_" }
    }
}

function Get-AppConfigDirectory {
    param([string]$AppName)
    $localAppData = [System.Environment]::GetFolderPath("LocalApplicationData")
    return Join-Path (Join-Path $localAppData $gusuOrganization) $AppName
}

function Get-AppLogDirectory {
    param([string]$AppName)
    $roamingAppData = [System.Environment]::GetFolderPath("ApplicationData")
    return Join-Path (Join-Path (Join-Path $roamingAppData $gusuOrganization) $AppName) "log"
}

function Test-PluginLoadSummaries {
    param(
        [string]$LogText,
        [string]$ProfileBucket
    )
    if ($LogText -match 'Errors occurred while loading plugins') {
        return $false
    }
    if ($LogText -match ',[ \t]+[1-9][0-9]* failed') {
        return $false
    }
    if ($LogText -notmatch 'Loaded [1-9][0-9]* plugin\(s\) from [^\r\n]*gusucommon, 0 failed') {
        return $false
    }
    $profilePattern = 'Loaded [1-9][0-9]* plugin\(s\) from [^\r\n]*' + [regex]::Escape($ProfileBucket) + ', 0 failed'
    if ($LogText -notmatch $profilePattern) {
        return $false
    }
    return $true
}

function Test-AppHelp {
    param(
        [string]$ExePath,
        [string]$Platform,
        [string]$SmokeRoot
    )

    $leaf = Split-Path -Leaf $ExePath
    $stdout = Join-Path $SmokeRoot "$leaf.$Platform.help.out"
    $stderr = Join-Path $SmokeRoot "$leaf.$Platform.help.err"
    $oldPlatform = [System.Environment]::GetEnvironmentVariable("QT_QPA_PLATFORM", [System.EnvironmentVariableTarget]::Process)
    $process = $null
    try {
        [System.Environment]::SetEnvironmentVariable("QT_QPA_PLATFORM", $Platform, [System.EnvironmentVariableTarget]::Process)
        $process = Start-Process -FilePath $ExePath -ArgumentList @("--help") -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
        $null = $process.Handle
        if (-not $process.WaitForExit(15000)) {
            Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
            return "$leaf --help with platform $Platform timed out"
        }
        $exitCode = $process.ExitCode
        if ($null -eq $exitCode) {
            return "$leaf --help with platform $Platform produced no exit code"
        }
        if ($exitCode -ne 0) {
            Write-Host "  $leaf --help ($Platform):"
            Show-File $stdout
            Show-File $stderr
            return "$leaf --help with platform $Platform failed with exit code $exitCode"
        }
        return $null
    }
    finally {
        if ($null -ne $process -and -not $process.HasExited) {
            Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
            [void]$process.WaitForExit(5000)
        }
        [System.Environment]::SetEnvironmentVariable("QT_QPA_PLATFORM", $oldPlatform, [System.EnvironmentVariableTarget]::Process)
    }
}

function Test-AppPluginLoad {
    param(
        [string]$AppName,
        [string]$ExePath,
        [string]$ProfileBucket,
        [string]$SmokeRoot
    )

    $leaf = Split-Path -Leaf $ExePath
    $workspaceName = "gusu-package-smoke-" + [Guid]::NewGuid().ToString("N")
    $registryPath = "HKCU:\Software\$gusuOrganization\$AppName\gusu\workspace"
    $hasLastWorkspace = $false
    $savedLastWorkspace = $null
    if (Test-Path -LiteralPath $registryPath) {
        $properties = Get-ItemProperty -LiteralPath $registryPath -ErrorAction SilentlyContinue
        if ($null -ne $properties -and ($properties.PSObject.Properties.Name -contains "last")) {
            $hasLastWorkspace = $true
            $savedLastWorkspace = $properties.last
        }
    }

    $logDir = Get-AppLogDirectory $AppName
    $existingLogs = @()
    if (Test-Path -LiteralPath $logDir) {
        $existingLogs = @(Get-ChildItem -LiteralPath $logDir -Filter "*.log" -File -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName })
    }

    $stdout = Join-Path $SmokeRoot "$leaf.plugins.out"
    $stderr = Join-Path $SmokeRoot "$leaf.plugins.err"
    $oldPlatform = [System.Environment]::GetEnvironmentVariable("QT_QPA_PLATFORM", [System.EnvironmentVariableTarget]::Process)
    $process = $null
    $failure = $null
    $success = $false
    $logText = ""

    try {
        [System.Environment]::SetEnvironmentVariable("QT_QPA_PLATFORM", "offscreen", [System.EnvironmentVariableTarget]::Process)
        $process = Start-Process -FilePath $ExePath -ArgumentList @("--workspace", $workspaceName) -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
        $null = $process.Handle
        $deadline = (Get-Date).AddSeconds(20)

        while ((Get-Date) -lt $deadline) {
            if ($process.HasExited) {
                $exitCode = $process.ExitCode
                if ($null -eq $exitCode) {
                    $failure = "$leaf exited during plugin-load smoke without an exit code"
                }
                else {
                    $failure = "$leaf exited during plugin-load smoke (exit code $exitCode)"
                }
                break
            }

            $newLogs = @()
            if (Test-Path -LiteralPath $logDir) {
                $newLogs = @(Get-ChildItem -LiteralPath $logDir -Filter "*.log" -File -ErrorAction SilentlyContinue | Where-Object { $existingLogs -notcontains $_.FullName })
            }
            if ($newLogs.Count -gt 0) {
                $logText = ($newLogs | ForEach-Object { Get-Content -Raw -LiteralPath $_.FullName }) -join "`n"
                if (Test-PluginLoadSummaries -LogText $logText -ProfileBucket $ProfileBucket) {
                    $success = $true
                    break
                }
            }
            Start-Sleep -Milliseconds 250
        }

        if ($success) {
            Start-Sleep -Milliseconds 750
            if ($process.HasExited) {
                $success = $false
                $exitCode = $process.ExitCode
                if ($null -eq $exitCode) {
                    $failure = "$leaf exited after loading plugins without an exit code"
                }
                else {
                    $failure = "$leaf exited after loading plugins (exit code $exitCode)"
                }
            }
        }
        elseif ($null -eq $failure) {
            $failure = "$leaf did not report gusucommon and $ProfileBucket plugins in its Qcw log"
        }

        if (-not $success) {
            if (-not [string]::IsNullOrEmpty($logText)) {
                Write-Host "  $leaf Qcw log:"
                $logText -split "`n" | ForEach-Object { Write-Host "  $_" }
            }
            Show-File $stdout
            Show-File $stderr
        }
    }
    catch {
        $failure = "$leaf plugin-load smoke failed: $($_.Exception.Message)"
    }
    finally {
        if ($null -ne $process -and -not $process.HasExited) {
            Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
            [void]$process.WaitForExit(5000)
        }

        # QSettings { } is native on Windows; restore the user's last workspace after the test.
        if ($hasLastWorkspace) {
            if (-not (Test-Path -LiteralPath $registryPath)) {
                $null = New-Item -Path $registryPath -Force
            }
            Set-ItemProperty -LiteralPath $registryPath -Name "last" -Value $savedLastWorkspace
        }
        elseif (Test-Path -LiteralPath $registryPath) {
            Remove-ItemProperty -LiteralPath $registryPath -Name "last" -ErrorAction SilentlyContinue
        }

        $workspaceDirectory = Join-Path (Get-AppConfigDirectory $AppName) $workspaceName
        if (Test-Path -LiteralPath $workspaceDirectory) {
            Remove-Item -LiteralPath $workspaceDirectory -Recurse -Force -ErrorAction SilentlyContinue
        }

        [System.Environment]::SetEnvironmentVariable("QT_QPA_PLATFORM", $oldPlatform, [System.EnvironmentVariableTarget]::Process)
    }

    if ($null -ne $failure) {
        return $failure
    }
    return $null
}

$buildPath = Resolve-RepoPath $BuildDir
$outputPath = Resolve-RepoPath $OutputDir
$buildCache = Join-Path $buildPath "CMakeCache.txt"

if (-not (Test-Path -LiteralPath $buildCache -PathType Leaf)) {
    Fail "no CMakeCache.txt in $buildPath; configure the build first"
}

$version = Get-ProjectVersion
$arch = Get-PackageArchitecture
$packageName = "gusu-$version-Windows-$arch"
$stageParent = Join-Path $buildPath "package\windows"
$stageDir = Join-Path $stageParent $packageName
$binDir = Join-Path $stageDir "bin"
$libDir = Join-Path $stageDir "lib"
$pluginRoot = Join-Path $libDir "gusu\plugins"
$qtPluginDir = Join-Path $libDir "qt6\plugins"
$translationsDir = Join-Path $stageDir "share\gusu\translations"
$archivePath = Join-Path $outputPath "$packageName.zip"

$windeployQtExe = Find-WindeployQt -QtBinPath $QtBin -BuildPath $buildPath
$windeployMode = "--release"
$isDebugConfig = $Config -match "Debug"
if ($isDebugConfig) {
    $windeployMode = "--debug"
}

Note "Using windeployqt: $windeployQtExe"
Note "Installing $buildPath ($Config) into $stageDir"
if (Test-Path -LiteralPath $stageParent) {
    Remove-Item -LiteralPath $stageParent -Recurse -Force
}
& cmake --install $buildPath --config $Config --prefix $stageDir
if ($LASTEXITCODE -ne 0) {
    Fail "cmake --install failed with exit code $LASTEXITCODE"
}

$exeCpp = Join-Path $binDir "gusu_cpp.exe"
$exeRust = Join-Path $binDir "gusu_rust.exe"
$exePython = Join-Path $binDir "gusu_python.exe"
Assert-File $exeCpp "executable"
Assert-File $exeRust "executable"
Assert-File $exePython "executable"
Assert-FilePattern $binDir "*qcommonworkbench*.dll" "bundled QCW library"
Assert-FilePattern $binDir "*qcwdocking*.dll" "bundled qcwdocking library"
Assert-FilePattern $binDir "*gusucore*.dll" "bundled gusu core library"
Assert-FilePattern $binDir "*gusuhtmlview*.dll" "bundled HTML view library"
foreach ($bucket in @("gusucommon", "gusucpp", "gusurust", "gusupython")) {
    $bucketDir = Join-Path $pluginRoot $bucket
    Assert-Directory $bucketDir "gusu plugin bucket"
    Assert-FilePattern $bucketDir "*.dll" "gusu plugin"
}

$inputs = @()
$inputs += $exeCpp
$inputs += $exeRust
$inputs += $exePython
$inputs += @(Get-ChildItem -LiteralPath $binDir -Filter "*.dll" -File -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName })
$inputs += @(Get-ChildItem -LiteralPath $pluginRoot -Recurse -Filter "*.dll" -File -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName })

$windeployArgs = @(
    $windeployMode,
    "--force",
    "--dir", $binDir,
    "--libdir", $binDir,
    "--plugindir", $qtPluginDir,
    "--translationdir", $translationsDir,
    # Deploy whole types instead of individual plugin names. windeployqt aborts when an
    # --include-plugins name is not present in the installed Qt (for example qtimageformats
    # plugins when that module is not installed).
    "--add-plugin-types", "platforms,imageformats,iconengines"
)
$windeployArgs += $inputs

Note "Deploying Qt runtime into bin/ and Qt plugins into lib/qt6/plugins"
New-Item -ItemType Directory -Path $qtPluginDir -Force | Out-Null
New-Item -ItemType Directory -Path $translationsDir -Force | Out-Null
$originalPath = $env:PATH
$windeployExit = 0
$env:PATH = "$binDir;$originalPath"
try {
    & $windeployQtExe @windeployArgs
    $windeployExit = $LASTEXITCODE
}
finally {
    $env:PATH = $originalPath
}
if ($windeployExit -ne 0) {
    Fail "windeployqt failed with exit code $windeployExit"
}

$isMsvcBuild = $false
$compilerFiles = @(Get-ChildItem -LiteralPath (Join-Path $buildPath "CMakeFiles") -Recurse -Filter "CMakeCXXCompiler.cmake" -File -ErrorAction SilentlyContinue)
foreach ($compilerFile in $compilerFiles) {
    $compilerText = Get-Content -Raw -LiteralPath $compilerFile.FullName
    if ($compilerText -match 'set\(CMAKE_CXX_COMPILER_ID "MSVC"\)') {
        $isMsvcBuild = $true
        break
    }
}

if ($isMsvcBuild -and -not $isDebugConfig) {
    # Microsoft supports deploying the redistributable CRT DLLs in the application-local folder.
    # Windows searches the executable's directory before System32, so this makes the package
    # self-contained without installing or updating the machine-wide Visual C++ Redistributable.
    # The Universal CRT is part of the supported Windows 10/11 systems.
    $msvcRuntimeDirectory = Resolve-MsvcCrtDirectory -Architecture $arch
    Note "Bundling the Visual C++ runtime DLLs from $msvcRuntimeDirectory into bin/"
    Copy-Item -Path (Join-Path $msvcRuntimeDirectory "*.dll") -Destination $binDir -Force
    # windeployqt's default MSVC compiler-runtime deployment copies vc_redist.x64.exe. The
    # app-local DLLs above replace it, so remove the installer to keep the package unambiguous.
    Get-ChildItem -LiteralPath $binDir -File -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '^(vc_redist|vcredist).*\.exe$' } |
        Remove-Item -Force
}

if ($isMsvcBuild) {
    if ($isDebugConfig) {
        $debugRuntime = @(Get-ChildItem -LiteralPath $binDir -File -ErrorAction SilentlyContinue | Where-Object {
            $_.Name -match '^(msvcp|vcruntime|concrt).*d\.dll$'
        })
        if ($debugRuntime.Count -eq 0) {
            Warn "the Debug package has no MSVC debug runtime DLLs in bin/; it is not intended for redistribution"
        }
    } else {
        Assert-File (Join-Path $binDir "vcruntime140.dll") "bundled Visual C++ runtime DLL"
        Assert-File (Join-Path $binDir "msvcp140.dll") "bundled Visual C++ runtime DLL"
        $redistInstallers = @(Get-ChildItem -LiteralPath $binDir -File -ErrorAction SilentlyContinue | Where-Object {
            $_.Name -match '^(vc_redist|vcredist).*\.exe$'
        })
        if ($redistInstallers.Count -gt 0) {
            Fail "the MSVC package still contains the Visual C++ Redistributable installer; the runtime must be bundled app-locally"
        }
    }
} else {
    $compilerRuntime = @(Get-ChildItem -LiteralPath $binDir -File -ErrorAction SilentlyContinue | Where-Object {
        $_.Name -match '^(libgcc_s.*|libstdc\+\+.*|libwinpthread.*)\.dll$'
    })
    if ($compilerRuntime.Count -eq 0) {
        Warn "no compiler runtime DLLs were found in bin/"
    }
}

$qtConfPath = Join-Path $binDir "qt.conf"
$qtConfContent = "[Paths]`r`nPrefix = ..`r`nLibraries = bin`r`nPlugins = lib/qt6/plugins`r`nTranslations = share/gusu/translations`r`n"
[System.IO.File]::WriteAllText($qtConfPath, $qtConfContent, [System.Text.Encoding]::ASCII)

# Verify the Windows-specific layout: the applications and their DLLs are together in bin/.
# Qt6Concurrent needs no entry here: QtConcurrent::run is header-only in practice, so the
# binaries have no PE import from Qt6Concurrent.dll even though CMake links Qt6::Concurrent.
$requiredQtDlls = @(
    "Qt6Core.dll",
    "Qt6Gui.dll",
    "Qt6Widgets.dll",
    "Qt6Svg.dll"
)
foreach ($dll in $requiredQtDlls) {
    Assert-File (Join-Path $binDir $dll) "Qt runtime DLL"
}
foreach ($relativePlugin in @(
    "platforms\qwindows.dll",
    "platforms\qoffscreen.dll",
    "imageformats\qjpeg.dll",
    "imageformats\qsvg.dll",
    "iconengines\qsvgicon.dll"
)) {
    Assert-File (Join-Path $qtPluginDir $relativePlugin) "Qt plugin"
}
foreach ($directory in @(
    (Join-Path $stageDir "share\gusu\themes"),
    (Join-Path $stageDir "share\gusu\themes\ui"),
    (Join-Path $stageDir "share\gusu\themes\editor"),
    $translationsDir
)) {
    Assert-Directory $directory "required directory"
}
Assert-FilePattern (Join-Path $stageDir "share\gusu\themes\ui") "*" "theme file"
Assert-FilePattern (Join-Path $stageDir "share\gusu\themes\editor") "*" "editor theme file"
Assert-FilePattern $translationsDir "*.qm" "translation file"

foreach ($stale in @(
    (Join-Path $stageDir "plugins"),
    (Join-Path $binDir "plugins"),
    (Join-Path $binDir "rust"),
    (Join-Path $binDir "themes"),
    (Join-Path $binDir "translations")
)) {
    if (Test-Path -LiteralPath $stale) {
        Fail "stale layout path exists: $stale"
    }
}

$qtConfLines = @(Get-Content -LiteralPath $qtConfPath | ForEach-Object { $_.Trim() })
foreach ($expected in @(
    "Prefix = ..",
    "Libraries = bin",
    "Plugins = lib/qt6/plugins",
    "Translations = share/gusu/translations"
)) {
    if ($qtConfLines -notcontains $expected) {
        Fail "bin/qt.conf is missing expected entry: $expected"
    }
}

$misplacedQt = @(Get-ChildItem -LiteralPath $libDir -Recurse -Filter "Qt6*.dll" -File -ErrorAction SilentlyContinue)
if ($misplacedQt.Count -gt 0) {
    Warn "Qt DLLs were also deployed under lib/; the Windows package expects them in bin/"
}

$smokeDir = Join-Path $stageParent "smoke"
if (Test-Path -LiteralPath $smokeDir) {
    Remove-Item -LiteralPath $smokeDir -Recurse -Force
}
New-Item -ItemType Directory -Path $smokeDir -Force | Out-Null

foreach ($name in @("QT_PLUGIN_PATH", "QML2_IMPORT_PATH", "QML_IMPORT_PATH", "QT_QPA_PLATFORM_PLUGIN_PATH")) {
    Remove-Item "Env:$name" -ErrorAction SilentlyContinue
}

# Keep the smoke test from finding Qt or other application DLLs in the build machine's PATH.
$smokeOriginalPath = $env:PATH
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"

Note "Running packaged smoke tests (offscreen, Windows platform, plugin load)"
$packagedApps = @(
    [pscustomobject]@{ Name = "gusu_cpp"; Exe = $exeCpp; Bucket = "gusucpp" },
    [pscustomobject]@{ Name = "gusu_rust"; Exe = $exeRust; Bucket = "gusurust" },
    [pscustomobject]@{ Name = "gusu_python"; Exe = $exePython; Bucket = "gusupython" }
)
foreach ($packagedApp in $packagedApps) {
    $failure = Test-AppHelp -ExePath $packagedApp.Exe -Platform "offscreen" -SmokeRoot $smokeDir
    if ($null -ne $failure) {
        Fail $failure
    }
    $failure = Test-AppHelp -ExePath $packagedApp.Exe -Platform "windows" -SmokeRoot $smokeDir
    if ($null -ne $failure) {
        Fail $failure
    }
    $failure = Test-AppPluginLoad -AppName $packagedApp.Name -ExePath $packagedApp.Exe -ProfileBucket $packagedApp.Bucket -SmokeRoot $smokeDir
    if ($null -ne $failure) {
        Fail $failure
    }
}
$env:PATH = $smokeOriginalPath

New-Item -ItemType Directory -Path $outputPath -Force | Out-Null
if (Test-Path -LiteralPath $archivePath) {
    Remove-Item -LiteralPath $archivePath -Force
}
Note "Creating $archivePath"
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [System.IO.Compression.ZipFile]::Open($archivePath, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    $basePath = [System.IO.Path]::GetFullPath($stageDir)
    if (-not $basePath.EndsWith([string][System.IO.Path]::DirectorySeparatorChar)) {
        $basePath += [string][System.IO.Path]::DirectorySeparatorChar
    }
    $basePathLength = $basePath.Length
    foreach ($file in @(Get-ChildItem -LiteralPath $stageDir -Recurse -File -Force -ErrorAction Stop)) {
        $fullPath = [System.IO.Path]::GetFullPath($file.FullName)
        $relativePath = $fullPath.Substring($basePathLength).Replace([string][System.IO.Path]::DirectorySeparatorChar, "/")
        $entryName = "$packageName/$relativePath"
        [void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $archive,
            $fullPath,
            $entryName,
            [System.IO.Compression.CompressionLevel]::Optimal)
    }
}
finally {
    $archive.Dispose()
}
$zip = [System.IO.Compression.ZipFile]::OpenRead($archivePath)
try {
    if ($zip.Entries.Count -eq 0) {
        Fail "the ZIP archive is empty"
    }
    $badEntries = @($zip.Entries | Where-Object { $_.FullName.Contains([char]92) })
    if ($badEntries.Count -gt 0) {
        Fail "the ZIP archive contains backslash entry separators"
    }
    $outsideEntries = @($zip.Entries | Where-Object { -not $_.FullName.StartsWith("$packageName/") })
    if ($outsideEntries.Count -gt 0) {
        Fail "the ZIP archive contains entries outside $packageName/"
    }
}
finally {
    $zip.Dispose()
}
Note "Package ready: $archivePath"
