# Baut kasse_sim.dll aus dem echten C++-Code der Kasse.
# Voraussetzung: g++ (z. B. scoop install mingw) und einmal "pio test -e native"
# im Ordner Kasse (laedt ArduinoJson nach Kasse/.pio/libdeps/native/ArduinoJson).
$ErrorActionPreference = 'Stop'
$hier = $PSScriptRoot
$repo = Resolve-Path (Join-Path $hier '..\..')
$json = Join-Path $repo 'Kasse\.pio\libdeps\native\ArduinoJson\src'
if (-not (Test-Path $json)) { throw "ArduinoJson fehlt. Zuerst im Ordner Kasse: pio test -e native" }
$quellen = Get-ChildItem (Join-Path $repo 'lib\Parksystem\src\*.cpp') | ForEach-Object { $_.FullName }
& g++ -std=gnu++17 -O2 -shared -static -o (Join-Path $hier 'kasse_sim.dll') (Join-Path $hier 'kasse_sim.cpp') @quellen `
    "-I$(Join-Path $repo 'lib\Parksystem\src')" "-I$json"
if ($LASTEXITCODE -ne 0) { throw "Build fehlgeschlagen" }
Write-Host "kasse_sim.dll gebaut"
