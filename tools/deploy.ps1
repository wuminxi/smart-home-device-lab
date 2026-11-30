$QtBin = "C:\Qt\6.11.2\mingw_64\bin"
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build"
$out = Join-Path $root "release"

$sim = Join-Path $build "sim.exe"
$mon = Join-Path $build "monitor.exe"
if (-not (Test-Path -LiteralPath $sim)) { throw "build not found, run cmake --build build first" }

New-Item -ItemType Directory -Force -Path $out | Out-Null
Copy-Item -LiteralPath $sim -Destination $out -Force
Copy-Item -LiteralPath $mon -Destination $out -Force

$deploy = Join-Path $QtBin "windeployqt.exe"
& $deploy --release --no-translations --no-system-d3d-compiler --no-opengl-sw (Join-Path $out "sim.exe")
& $deploy --release --no-translations --no-system-d3d-compiler --no-opengl-sw (Join-Path $out "monitor.exe")

Write-Output "done: $out"
Get-ChildItem -LiteralPath $out -File | Where-Object { $_.Extension -eq '.exe' -or $_.Extension -eq '.dll' } |
    Select-Object Name, @{N = 'MB'; E = { [math]::Round($_.Length / 1MB, 2) } } |
    Format-Table -AutoSize
