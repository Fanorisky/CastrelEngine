# Use the packaged SDK with nothing but Windows on the path.
$env:Path = "$env:SystemRoot\System32;$env:SystemRoot"
$env:SDL_VIDEO_DRIVER = 'dummy'
$env:SDL_AUDIO_DRIVER = 'dummy'
Expand-Archive (Get-Item dist\castrel-*-windows-x86_64.zip) "$env:RUNNER_TEMP\a folder"
$sdk = (Get-Item "$env:RUNNER_TEMP\a folder\*").FullName
$rook = "$sdk\bin\rook.exe"
Set-Location $env:RUNNER_TEMP
foreach ($tool in 'rook', 'castlevm', 'rkslc') {
  & "$sdk\bin\$tool.exe" --version; if ($LASTEXITCODE) { exit 1 }
}
& $rook new demo --game; if ($LASTEXITCODE) { exit 1 }
& $rook test demo; if ($LASTEXITCODE) { exit 1 }
$line = & $rook run "$sdk\examples\relay" --headless --frames 820 --input "$sdk\examples\relay\perfect.input" --screenshot relay.png
if ($line -ne 'Neon Relay clear: 12/12 CELLS    BEST COMBO 12') { $line; exit 1 }
if (Test-Path "$sdk\share\castrel\web") {
  & $rook build demo --target web -o web; if ($LASTEXITCODE) { exit 1 }
  if (-not (Test-Path web\index.html)) { exit 1 }
}
# The Android tools come from the runner, the runtime from the archive.
if (Test-Path "$sdk\share\castrel\android") {
  & "$env:ANDROID_HOME\cmdline-tools\latest\bin\sdkmanager.bat" 'build-tools;36.0.0' 'platforms;android-36' | Out-Null
  & $rook doctor android; if ($LASTEXITCODE) { exit 1 }
  & $rook build "$sdk\examples\moonkeep" --target android -o moonkeep.apk; if ($LASTEXITCODE) { exit 1 }
  & (Get-Item "$env:ANDROID_HOME\build-tools\36.0.0\apksigner.bat").FullName verify moonkeep.apk; if ($LASTEXITCODE) { exit 1 }
}
