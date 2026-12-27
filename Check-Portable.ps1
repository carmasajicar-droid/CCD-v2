param([ValidateSet("Both","VST3","Standalone")][string]$Format = "Both")
$ErrorActionPreference = 'Stop'
$build = Join-Path $PSScriptRoot 'build-v2'
$release = Join-Path $build 'CCDv2_artefacts\Release'
$stage = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ('CCD-stage-' + [guid]::NewGuid().ToString('N')))
$previous = $env:CCD_V2_PROFILE_ROOT
try {
    foreach ($kind in 'VST3','Standalone') {
        if ($Format -ne 'Both' -and $kind -ne $Format) { continue }
        $profile = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ('CCD-verify-' + [guid]::NewGuid().ToString('N')))
        $env:CCD_V2_PROFILE_ROOT = $profile.FullName
        $db = New-Item -ItemType Directory -Path (Join-Path $profile.FullName 'Local\CCD_v2\Database')
        # A synthetic device with no samples or preset files exercises the real kit view.
        [IO.File]::WriteAllText((Join-Path $db.FullName 'catalog.json'),
            '{"schema":1,"machines":[{"folder":"CCD Probe","id":"probe","key":"probe","count":0}]}')
        if ($kind -eq 'VST3') {
            Copy-Item -LiteralPath (Join-Path $build 'CCDHost.exe') -Destination $stage.FullName
            Copy-Item -LiteralPath (Join-Path $release 'VST3\CCD v2.vst3') -Destination $stage.FullName -Recurse
            $app = Join-Path $stage.FullName 'CCDHost.exe'
            $module = Join-Path $stage.FullName 'CCD v2.vst3\Contents\x86_64-win\CCD v2.vst3'
            $arguments = '"'+ (Join-Path $stage.FullName 'CCD v2.vst3') + '" --check-ccd-resources'
        } else {
            Copy-Item -LiteralPath (Join-Path $release 'Standalone\CCD v2.exe') -Destination $stage.FullName
            $app = $module = Join-Path $stage.FullName 'CCD v2.exe'
            $arguments = '--check-ccd-resources'
        }
        Write-Output "$kind $((Get-FileHash -LiteralPath $module).Hash)"
        $proc = Start-Process -FilePath $app -WorkingDirectory $stage.FullName -ArgumentList $arguments -WindowStyle Hidden -PassThru -Wait
        $result = Join-Path $profile.FullName 'result.txt'
        if (Test-Path -LiteralPath $result) { Get-Content -LiteralPath $result }
        if ($proc.ExitCode -ne 0 -or !(Test-Path -LiteralPath $result) -or
            (Get-Content -LiteralPath $result -Tail 1) -ne 'PASS') {
            throw "$kind failed ($($proc.ExitCode)) in $profile"
        }
    }
    Write-Output "OK $stage"
} finally {
    $env:CCD_V2_PROFILE_ROOT = $previous
}
