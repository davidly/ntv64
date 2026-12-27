$ErrorActionPreference = 'Stop'
$version = '2.32.10'
$base = Join-Path $env:LOCALAPPDATA 'ntv64'
$zip = Join-Path $base "SDL2-devel-$version-VC.zip"
New-Item -ItemType Directory -Force $base | Out-Null
Invoke-WebRequest "https://github.com/libsdl-org/SDL/releases/download/release-$version/SDL2-devel-$version-VC.zip" -OutFile $zip
if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne 'af347939395a58b365846aaea27391e69f9ec9d4dd650d6ac40802159b418a6e') {
    throw 'Unexpected SDL2 archive digest'
}
Expand-Archive -Path $zip -DestinationPath $base -Force
$env:SDL2_DIR = Join-Path $base "SDL2-$version"
Write-Host "SDL2_DIR=$env:SDL2_DIR"
