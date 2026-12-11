param([string]$QtPrefix)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build"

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
