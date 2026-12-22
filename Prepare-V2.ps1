# Run once before starting CCD v2. Never replace an existing profile or index.
$ErrorActionPreference = 'Stop'
$source = Join-Path $PSScriptRoot 'Database'
$cache = Join-Path $env:LOCALAPPDATA 'CCD_v2'
$prefs = Join-Path $env:APPDATA 'CCD_v2'
$target = Join-Path $cache 'Database'
foreach($dir in @($cache,$prefs,(Join-Path $prefs 'Presets'),$source)){
    if ((Test-Path -LiteralPath $dir) -and ((Get-Item -LiteralPath $dir).Attributes -band [IO.FileAttributes]::ReparsePoint)) {throw "Unexpected link $dir"}
}
if (!(Test-Path -LiteralPath "$source\catalog.json")) {throw 'Missing database in the v2 copy'}
[IO.Directory]::CreateDirectory((Join-Path $prefs 'Presets')) | Out-Null
[IO.Directory]::CreateDirectory($cache) | Out-Null
if (Test-Path -LiteralPath $target) {
    if (!(Test-Path -LiteralPath "$target\catalog.json")) {throw 'Existing v2 database is incomplete'}
    Write-Output 'Existing CCD_v2 database preserved'
    exit 0
}
if (Get-ChildItem -LiteralPath $source -Recurse -Attributes ReparsePoint) {throw 'Unexpected link in the copy'}
$stage = Join-Path $cache ('seed-' + [guid]::NewGuid().ToString('N'))
Copy-Item -LiteralPath $source -Destination $stage -Recurse
foreach ($file in Get-ChildItem -LiteralPath $source -File -Recurse) {
    $copy = Join-Path $stage $file.FullName.Substring($source.Length+1)
    if ((Get-FileHash -LiteralPath $copy).Hash -ne (Get-FileHash -LiteralPath $file.FullName).Hash) {throw "Copy mismatch $copy"}
}
[IO.Directory]::Move($stage,$target)
Write-Output "CCD_v2 data verified in $target"
