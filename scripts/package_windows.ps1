# Empaquete Remote-Sensing Studio v2.0.0 en archive Windows autonome
param(
    [string]$BuildDir = "build",
    [string]$OutDir = "dist\RemoteSensing-2.0.0-win64"
)

$ErrorActionPreference = "Stop"
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH

if (Test-Path $OutDir) { Remove-Item -Recurse -Force $OutDir }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

Copy-Item "$BuildDir\rmtsensing_qt.exe" $OutDir
Copy-Item "$BuildDir\rmtsensing_cli.exe" $OutDir
Copy-Item -Recurse "data" "$OutDir\data"
Copy-Item -Recurse "examples" "$OutDir\examples"
Copy-Item "README.md","CHANGELOG.md","VERSION" $OutDir

# Deploiement des DLL Qt 6
if (Get-Command windeployqt6 -ErrorAction SilentlyContinue) {
    windeployqt6 --no-translations --no-opengl-sw "$OutDir\rmtsensing_qt.exe"
} else {
    Write-Warning "windeployqt6 introuvable dans le PATH"
}

# Copie des DLL runtime MSYS2 essentielles (libtiff, gcc, stdc++, etc.)
$runtimeDlls = @(
    "libgcc_s_seh-1.dll",
    "libstdc++-6.dll",
    "libwinpthread-1.dll",
    "libtiff-6.dll",
    "libjpeg-8.dll",
    "liblzma-5.dll",
    "libzstd.dll",
    "zlib1.dll",
    "libdeflate.dll",
    "libLerc.dll",
    "libwebp-7.dll",
    "libjbig-0.dll"
)
foreach ($dll in $runtimeDlls) {
    $src = "C:\msys64\ucrt64\bin\$dll"
    if (Test-Path $src) {
        Copy-Item $src $OutDir -Force
    }
}

$zipPath = "$OutDir.zip"
if (Test-Path $zipPath) { Remove-Item -Force $zipPath }
Compress-Archive -Path "$OutDir\*" -DestinationPath $zipPath -Force
Write-Output "Paquet Windows autonome genere : $zipPath"
