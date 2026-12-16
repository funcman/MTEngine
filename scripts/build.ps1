param(
    [string]$QtPrefix,
    [switch]$Clean,
    [switch]$AllClean
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build"

if ($Clean -or $AllClean) {
    $outputPaths = foreach ($name in @("build", "bin", "lib")) {
        $path = [IO.Path]::GetFullPath((Join-Path $root $name))
        if ((Split-Path -Parent $path) -ne $root) {
            throw "Refusing to clean outside the project: $path"
        }
        if (Test-Path -LiteralPath $path) {
            $item = Get-Item -Force -LiteralPath $path
            if (-not $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                throw "Expected a regular build directory: $path"
            }
        }
        $path
    }

    if ($QtPrefix) {
        $qtPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($QtPrefix).TrimEnd('\', '/')
        if ($qtPath -eq (Join-Path $build "qt")) {
            $QtPrefix = $null
        } else {
            foreach ($path in $outputPaths) {
                if ($qtPath -eq $path -or $qtPath.StartsWith("$path\", [StringComparison]::OrdinalIgnoreCase)) {
                    throw "The supplied Qt installation would be removed by the clean: $qtPath"
                }
            }
        }
    }

    if ($AllClean) {
        $submoduleChanges = @(git -C $root submodule --quiet foreach --recursive 'git status --porcelain --untracked-files=normal --ignore-submodules=none')
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        $submoduleRevisions = @(git -C $root submodule status --recursive)
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        $changedRevisions = @($submoduleRevisions | Where-Object { $_ -match '^[+U]' })
        if ($submoduleChanges -or $changedRevisions) {
            throw "Submodules have local changes or different revisions. AllClean stopped.`n$($submoduleChanges -join "`n")`n$($changedRevisions -join "`n")"
        }

        git -C $root submodule deinit --all
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }

    foreach ($path in $outputPaths) {
        if (Test-Path -LiteralPath $path) {
            Remove-Item -LiteralPath $path -Recurse -Force
        }
    }
}

git -C $root submodule update --init --recursive
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (-not $QtPrefix) {
    $qtSource = Join-Path $root "3rd/qtbase"
    if (-not (Test-Path (Join-Path $qtSource "CMakeLists.txt"))) {
        throw "Provide -QtPrefix for Qt 6.8.5 or initialize 3rd/qtbase."
    }
    $QtPrefix = Join-Path $build "qt"
    $qtBuild = Join-Path $build "qtbase"
    cmake -Wno-deprecated -S $qtSource -B $qtBuild -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$QtPrefix" -DQT_BUILD_TESTS=OFF -DQT_BUILD_EXAMPLES=OFF
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    cmake --build $qtBuild
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    cmake --install $qtBuild
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$engineBuild = Join-Path $build "engine"
cmake -Wno-deprecated -S $root -B $engineBuild -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$QtPrefix"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
cmake --build $engineBuild
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$deploy = Join-Path $QtPrefix "bin/windeployqt.exe"
if (Test-Path $deploy) {
    $deployTemp = Join-Path $build "deploy-temp"
    New-Item -ItemType Directory -Force $deployTemp | Out-Null
    $previousTemp = $env:TEMP
    $previousTmp = $env:TMP
    try {
        $env:TEMP = $deployTemp
        $env:TMP = $deployTemp
        & $deploy (Join-Path $root "bin/MTEngine.exe")
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    } finally {
        $env:TEMP = $previousTemp
        $env:TMP = $previousTmp
    }
}
