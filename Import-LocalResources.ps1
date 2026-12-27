# Optional, one-time migration for machines that already have local resources.
# No folders from the build machine are required by the plugin.
param(
    [string]$PhotoFolder = (Join-Path $PSScriptRoot 'Photos'),
    [string]$LegacySampleRoot
)
$ErrorActionPreference = 'Stop'
$base = Join-Path $env:LOCALAPPDATA 'CCD_v2'
$dest = Join-Path $base 'Photos'
function Assert-CcdOrdinaryPath([string]$path) {
    if ((Test-Path -LiteralPath $path) -and
        ((Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unexpected link at $path"
    }
}
Assert-CcdOrdinaryPath $base
Assert-CcdOrdinaryPath $dest
if ($LegacySampleRoot) {
    # Only associate the default database after checking that its relative
    # paths actually point to the existing sample library.
    $samples = (Get-Item -LiteralPath $LegacySampleRoot).FullName
    $db = Join-Path $base 'Database'
    $catalog = Get-Content -LiteralPath (Join-Path $db 'catalog.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $device = $catalog.machines | Where-Object { $_.count -gt 0 } | Select-Object -First 1
    if (!$device -or $device.key -notmatch '^[a-zA-Z0-9._-]+$') { throw 'No existing device index' }
    $index = Get-Content -LiteralPath (Join-Path $db "index/$($device.key).json") -Raw -Encoding UTF8 | ConvertFrom-Json
    $file = Join-Path (Join-Path $samples $device.folder) $index.sounds[0].path
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw 'Sample root does not match the existing index' }
    $marker = Join-Path $base 'sample-root.txt'
    Assert-CcdOrdinaryPath $marker
    if (!(Test-Path -LiteralPath $marker)) {
        $bytes = [Text.Encoding]::UTF8.GetBytes($samples)
        $stream = [IO.File]::Open($marker,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write)
        try { $stream.Write($bytes,0,$bytes.Length) } finally { $stream.Dispose() }
        Write-Output 'Legacy sample root saved locally'
    } else { Write-Output 'Previous sample root preserved' }
}
if (Test-Path -LiteralPath $PhotoFolder -PathType Container) {
    Assert-CcdOrdinaryPath $PhotoFolder
    [IO.Directory]::CreateDirectory($dest) | Out-Null
    foreach ($photo in Get-ChildItem -LiteralPath $PhotoFolder -File) {
        if ($photo.Extension -notin '.jpg','.jpeg','.png') { continue }
        Assert-CcdOrdinaryPath $photo.FullName
        $target = Join-Path $dest $photo.Name
        if (Test-Path -LiteralPath $target) {
            Write-Output "Preserved $($photo.Name)"
            continue
        }
        [IO.File]::Copy($photo.FullName,$target,$false)
        if ((Get-FileHash -LiteralPath $photo.FullName).Hash -ne (Get-FileHash -LiteralPath $target).Hash) {
            throw "Copy mismatch for $($photo.Name)"
        }
        Write-Output "Copied $($photo.Name)"
    }
}
