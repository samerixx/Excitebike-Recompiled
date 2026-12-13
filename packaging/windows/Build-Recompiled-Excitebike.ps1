$ErrorActionPreference = 'Stop'

try {
    Add-Type -AssemblyName System.Windows.Forms

    $romDialog = New-Object System.Windows.Forms.OpenFileDialog
    $romDialog.Title = 'Select your original Excitebike NES ROM'
    $romDialog.Filter = 'NES ROM (*.nes)|*.nes|All files (*.*)|*.*'
    $romDialog.CheckFileExists = $true
    $romDialog.Multiselect = $false
    if ($romDialog.ShowDialog() -ne [System.Windows.Forms.DialogResult]::OK) {
        Write-Host 'No ROM selected; build cancelled.'
        exit 0
    }

    $romPath = [System.IO.Path]::GetFullPath($romDialog.FileName)
    $romBytes = [System.IO.File]::ReadAllBytes($romPath)
    if ($romBytes.Length -lt 16 -or
        $romBytes[0] -ne 0x4E -or $romBytes[1] -ne 0x45 -or
        $romBytes[2] -ne 0x53 -or $romBytes[3] -ne 0x1A) {
        throw 'Selected file is not a valid iNES .nes ROM.'
    }

    $msysRoot = if ($env:MSYS2_ROOT) {
        $env:MSYS2_ROOT
    } else {
        Join-Path $env:LOCALAPPDATA 'MSYS2'
    }
    $ucrtBin = Join-Path $msysRoot 'ucrt64\bin'
    $usrBin = Join-Path $msysRoot 'usr\bin'
    $cmake = Join-Path $ucrtBin 'cmake.exe'
    $ninja = Join-Path $ucrtBin 'ninja.exe'
    $compiler = Join-Path $ucrtBin 'c++.exe'
    $sdlConfig = Join-Path $ucrtBin '..\lib\cmake\SDL2\SDL2Config.cmake'

    foreach ($tool in @($cmake, $ninja, $compiler, $sdlConfig)) {
        if (-not (Test-Path -LiteralPath $tool -PathType Leaf)) {
            throw @"
MSYS2 UCRT64 build tools or SDL2 are missing.
Install MSYS2, open its UCRT64 terminal, and run:
  pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-SDL2
Then run this launcher again. If MSYS2 is installed elsewhere, set MSYS2_ROOT to its root folder.
"@
        }
    }

    $env:PATH = "$ucrtBin;$usrBin;$env:PATH"
    $projectRoot = [System.IO.Path]::GetFullPath($PSScriptRoot)
    while (-not (Test-Path -LiteralPath (Join-Path $projectRoot 'CMakeLists.txt') -PathType Leaf)) {
        $parent = Split-Path $projectRoot -Parent
        if ($parent -eq $projectRoot) {
            throw 'Could not find the project CMakeLists.txt above the launcher.'
        }
        $projectRoot = $parent
    }
    $buildDir = Join-Path $projectRoot 'build-recompiled'

    Write-Host 'Configuring the native recompilation build...'
    $configureArgs = @(
        '-S', $projectRoot,
        '-B', $buildDir,
        '-G', 'Ninja',
        '-DCMAKE_BUILD_TYPE=Release',
        "-DCMAKE_MAKE_PROGRAM=$ninja",
        "-DCMAKE_CXX_COMPILER=$compiler",
        "-DSDL2_DIR=$(Join-Path $ucrtBin '..\lib\cmake\SDL2')",
        "-DEXCITEBIKE_ROM=$romPath"
    )
    & $cmake @configureArgs
    if ($LASTEXITCODE -ne 0) {
        throw "CMake configure failed with exit code $LASTEXITCODE."
    }

    Write-Host 'Building the statically recompiled game...'
    & $cmake --build $buildDir --target excitebike_pc
    if ($LASTEXITCODE -ne 0) {
        throw "Build failed with exit code $LASTEXITCODE."
    }

    Write-Host ''
    Write-Host 'Build complete. The executable and selected ROM are in:'
    Write-Host "  $buildDir"
    Write-Host 'Run excitebike_pc.exe from that folder.'
    Start-Process explorer.exe -ArgumentList "`"$buildDir`""
} catch {
    Write-Host "Error: $_" -ForegroundColor Red
    exit 1
}
