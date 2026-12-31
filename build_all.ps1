<#
.SYNOPSIS
    Builds and merges ANUBIS // SCALEWATCH firmware for all 5 supported ESP32 boards.
.EXAMPLE
    .\build_all.ps1
    .\build_all.ps1 -Boards cyd,tdeck
#>
param(
    [string[]]$Boards = @("tdongle-c5", "sticks3", "cyd", "cyd-32", "tdeck", "nm-cyd-c5")
)

$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $Root

$env:IDF_PATH = "C:\esp\v6.1\esp-idf"
$env:IDF_TOOLS_PATH = "C:\Espressif"
$Py = "C:\Espressif\tools\python\v6.1\venv\Scripts\python.exe"

$ToolPaths = @(
    "C:\Espressif\tools\python\v6.1\venv\Scripts",
    "C:\Espressif\tools\riscv32-esp-elf\esp-15.2.0_20251204\riscv32-esp-elf\bin",
    "C:\Espressif\tools\xtensa-esp-elf\esp-15.2.0_20251204\xtensa-esp-elf\bin",
    "C:\Espressif\tools\cmake\4.0.3\bin",
    "C:\Espressif\tools\ccache\4.12.1\ccache-4.12.1-windows-x86_64"
)
$NinjaDirs = Get-ChildItem "C:\Espressif\tools\ninja" -Directory -ErrorAction SilentlyContinue
foreach ($d in $NinjaDirs) { $ToolPaths += $d.FullName }
$RomDir = Get-ChildItem "C:\Espressif\tools\esp-rom-elfs" -Directory -ErrorAction SilentlyContinue | Select-Object -First 1
if ($RomDir) { $env:ESP_ROM_ELF_DIR = $RomDir.FullName }
$env:PATH = ($ToolPaths -join ";") + ";" + $env:PATH

$BoardMap = @{
    "tdongle-c5" = "esp32c5"
    "sticks3"    = "esp32s3"
    "cyd"        = "esp32"
    "cyd-32"     = "esp32"
    "tdeck"      = "esp32s3"
    "nm-cyd-c5"  = "esp32c5"
}

$OutDir = Join-Path $Root "docs\firmware"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

$Summary = @()

$FlatBoards = @()
foreach ($b in $Boards) { $FlatBoards += ($b -split ',') }

foreach ($slug in $FlatBoards) {
    if (-not $BoardMap.ContainsKey($slug)) {
        throw "Unknown board slug: $slug"
    }
    $chip = $BoardMap[$slug]
    $buildDir = Join-Path $Root "build\$slug"
    $sdkCfg   = Join-Path $buildDir "sdkconfig"
    $defaults = "sdkconfig.defaults;sdkconfig.board.$slug"

    Write-Host "`n================================================================" -ForegroundColor Magenta
    Write-Host "  BUILDING ANUBIS // SCALEWATCH -> $slug ($chip)" -ForegroundColor Yellow
    Write-Host "================================================================" -ForegroundColor Magenta

    New-Item -ItemType Directory -Force -Path $buildDir | Out-Null

    & cmake -G Ninja `
        -S $Root `
        -B $buildDir `
        -DPYTHON_DEPS_CHECKED=1 `
        -DPYTHON="$Py" `
        -DIDF_TARGET="$chip" `
        -DSDKCONFIG="$sdkCfg" `
        -DSDKCONFIG_DEFAULTS="$defaults" `
        -DCCACHE_ENABLE=1
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed for $slug" }

    & ninja -C $buildDir
    if ($LASTEXITCODE -ne 0) { throw "Ninja build failed for $slug" }

    # Parse flash_args produced by ESP-IDF to guarantee exact per-chip offsets and flash params
    $flashArgsPath = Join-Path $buildDir "flash_args"
    if (-not (Test-Path $flashArgsPath)) { throw "Missing flash_args in $buildDir" }
    $rawTokens = (Get-Content $flashArgsPath -Raw) -split '\s+' | Where-Object { $_ -ne '' }

    $mergeArgs = @("-m", "esptool", "--chip", $chip, "merge-bin")
    $outBin = Join-Path $OutDir "scalewatch-$slug-merged.bin"
    $mergeArgs += @("-o", $outBin)

    $i = 0
    while ($i -lt $rawTokens.Count) {
        $tok = $rawTokens[$i]
        if ($tok -like "--*") {
            $mergeArgs += $tok
            if (($i + 1) -lt $rawTokens.Count -and -not ($rawTokens[$i + 1] -like "--*")) {
                $mergeArgs += $rawTokens[$i + 1]
                $i += 2
            } else {
                $i += 1
            }
        } elseif ($tok -match '^0x[0-9a-fA-F]+$') {
            $relBin = $rawTokens[$i + 1]
            $absBin = Join-Path $buildDir $relBin
            $mergeArgs += @($tok, $absBin)
            $i += 2
        } else {
            $i += 1
        }
    }

    Write-Host "Merging flash image -> $outBin" -ForegroundColor Cyan
    & $Py @mergeArgs
    if ($LASTEXITCODE -ne 0) { throw "esptool merge-bin failed for $slug" }

    $sz = (Get-Item $outBin).Length
    $appBin = Join-Path $buildDir "anubis_scales_os.bin"
    $appSz = if (Test-Path $appBin) { (Get-Item $appBin).Length } else { 0 }

    # App-only image + version file for over-the-air updates (see main/ota_update.c)
    Copy-Item $appBin (Join-Path $OutDir "scalewatch-$slug-app.bin") -Force
    $ver = (Get-Content (Join-Path $Root "version.txt") -Raw).Trim()
    $json = '{"version":"' + $ver + '","board":"' + $slug + '","size":' + $appSz + '}'
    [System.IO.File]::WriteAllText((Join-Path $OutDir "scalewatch-$slug-app.json"), $json + "`n")
    $Summary += [PSCustomObject]@{
        Board     = $slug
        Chip      = $chip
        AppKB     = [math]::Round($appSz / 1024, 1)
        MergedKB  = [math]::Round($sz / 1024, 1)
        Output    = $outBin
    }
}

Write-Host "`n================================================================" -ForegroundColor Green
Write-Host "  ALL REQUESTED ANUBIS // SCALEWATCH BUILDS SUCCEEDED!" -ForegroundColor Green
Write-Host "================================================================" -ForegroundColor Green
$Summary | Format-Table -AutoSize
