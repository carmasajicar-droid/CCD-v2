param([switch]$Installed,[string]$LegacyPlugin)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
$build = Join-Path $PSScriptRoot 'build-v2'
$testDir = Join-Path $build ("Check-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $testDir | Out-Null
$short = (New-Object -ComObject Scripting.FileSystemObject).GetFolder($testDir).ShortPath
$original = if ($LegacyPlugin) { (Resolve-Path -LiteralPath $LegacyPlugin).Path } else { Join-Path $env:CommonProgramFiles 'VST3\CCD.vst3' }
$plugin = Join-Path $build 'CCDv2_artefacts\Release\VST3\CCD v2.vst3'
if ($Installed) { $plugin = Join-Path $env:CommonProgramFiles 'VST3\CCD v2.vst3' }
function Invoke-CcdValidation([string]$binary, [string[]]$arguments) {
    & (Join-Path $build $binary) @arguments
    if ($LASTEXITCODE -ne 0) { throw "$binary failed ($LASTEXITCODE)" }
}
Invoke-CcdValidation 'CCDTests.exe' @('--gtest_brief=1', "--gtest_output=xml:$short\Tests.xml")
Invoke-CcdValidation 'CCDHost.exe' @('--pair', $original, $plugin)
Invoke-CcdValidation 'CCDHost.exe' @($plugin)
Invoke-CcdValidation 'CCDPreview.exe' @($testDir)
Write-Output "OK $testDir"
