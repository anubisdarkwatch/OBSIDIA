<#
.SYNOPSIS
    Flashes a pre-merged ANUBIS // SCALEWATCH firmware image to a connected board.
.EXAMPLE
    .\flash_board.ps1 -Board tdongle-c5 -Port COM11
    .\flash_board.ps1 -Board tdeck -Port COM17
#>
param(
    [Parameter(Mandatory=$true)]
    [ValidateSet("tdongle-c5", "sticks3", "cyd", "cyd-32", "tdeck", "nm-cyd-c5")]
    [string]$Board,

    [Parameter(Mandatory=$true)]
    [string]$Port,

    [int]$Baud = 460800
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$Py = "C:\Espressif\tools\python\v6.1\venv\Scripts\python.exe"

$ChipMap = @{
    "tdongle-c5" = "esp32c5"
    "sticks3"    = "esp32s3"
    "cyd"        = "esp32"
    "cyd-32"     = "esp32"
    "tdeck"      = "esp32s3"
    "nm-cyd-c5"  = "esp32c5"
}

$Chip = $ChipMap[$Board]
$Bin  = Join-Path $Root "docs\firmware\scalewatch-$Board-merged.bin"

if (-not (Test-Path $Bin)) {
    throw "Merged firmware not found: $Bin. Run .\build_all.ps1 -Boards $Board first."
}

Write-Host "Flashing ANUBIS // SCALEWATCH ($Board / $Chip) to $Port..." -ForegroundColor Yellow
& $Py -m esptool --chip $Chip -p $Port -b $Baud --before default-reset --after hard-reset write-flash --flash-mode dio --flash-size detect 0x0 $Bin
if ($LASTEXITCODE -ne 0) { throw "Flash failed!" }
Write-Host "Flash complete! Resetting board..." -ForegroundColor Green
