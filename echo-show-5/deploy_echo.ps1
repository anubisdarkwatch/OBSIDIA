<#
  Deploy OBSIDIA Deck APK to an unlocked Amazon Echo Show 5 (cronos) via ADB.
  Usage: .\deploy_echo.ps1 [-ApkPath ".\app\build\outputs\apk\debug\app-debug.apk"]
#>
param(
    [string]$ApkPath = "$PSScriptRoot\app\build\outputs\apk\debug\app-debug.apk"
)

$ErrorActionPreference = "Stop"
Write-Host "=== OBSIDIA // ECHO SHOW 5 (CRONOS) ADB DEPLOY ===" -ForegroundColor Red

adb devices
if (-not (Test-Path $ApkPath)) {
    throw "APK not found at $ApkPath. Build the APK first (Android Studio or Gradle)."
}

Write-Host "Installing OBSIDIA Launcher APK..." -ForegroundColor Cyan
adb install -r $ApkPath

Write-Host "Granting BLE, Wi-Fi & Far-Field Mic permissions..." -ForegroundColor Cyan
adb shell pm grant com.anubis.obsidia android.permission.ACCESS_FINE_LOCATION
adb shell pm grant com.anubis.obsidia android.permission.ACCESS_COARSE_LOCATION
adb shell pm grant com.anubis.obsidia android.permission.RECORD_AUDIO

Write-Host "Launching OBSIDIA fullscreen..." -ForegroundColor Green
adb shell am start -n com.anubis.obsidia/.MainActivity
Write-Host "Done! To set OBSIDIA as default Home Launcher, press Home or run:" -ForegroundColor Yellow
Write-Host "  adb shell cmd package set-home-activity com.anubis.obsidia/.MainActivity"
