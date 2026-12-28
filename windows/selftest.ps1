# Runs Whisku.exe's self-tests one after another and shows each log. Fails if any test failed.
# GitHub Actions runs it after build.bat (build.yml and release.yml). By hand: powershell -File windows\selftest.ps1
# -PeerCode: a pairing code that a Mac has joined, to test Cat Link with a real Mac (optional; never shown).
param([string]$PeerCode = "")

Set-Location $PSScriptRoot
if (-not (Test-Path .\Whisku.exe)) {
    # Starting a missing exe would open an error dialog and hang the job.
    Write-Host "Whisku.exe is missing: run build.bat first."
    exit 1
}

# Runs one self-test and waits up to 5 minutes. Returns $true if it passed.
function Invoke-SelfTest([string[]]$Arguments, [string]$Log) {
    Write-Host ""
    Write-Host "==> Whisku.exe $($Arguments[0])"   # only the option: the rest can be a pairing code
    Remove-Item $Log -ErrorAction SilentlyContinue
    $p = Start-Process -FilePath .\Whisku.exe -ArgumentList $Arguments -PassThru
    $null = $p.Handle   # keeps the exit code readable once it ends
    $finished = $p.WaitForExit(5 * 60 * 1000)
    if (-not $finished) {
        try { $p.Kill() } catch {}
        Write-Host "Still running after 5 minutes, so it was stopped."
    }
    if (Test-Path $Log) { Get-Content $Log | Out-Host }
    return ($finished -and $p.ExitCode -eq 0)
}

$failed = @()

# Cat Link uses the public relay server, which can be down for a moment, so it gets one retry.
$link = @("--link-selftest")
if ($PeerCode) { $link += $PeerCode }
if (-not (Invoke-SelfTest $link "whisku-selftest.txt")) {
    Write-Host "Cat Link failed. Trying once more in 20 seconds."
    Start-Sleep -Seconds 20
    if (-not (Invoke-SelfTest $link "whisku-selftest.txt")) { $failed += "--link-selftest" }
}

$tests = [ordered]@{
    "--claude-selftest"   = "whisku-claude-selftest.txt"
    "--break-selftest"    = "whisku-break-selftest.txt"
    "--update-selftest"   = "whisku-update-selftest.txt"
    "--settings-selftest" = "whisku-settings-selftest.txt"
    "--keyboard-selftest" = "whisku-keyboard-selftest.txt"
    "--text-selftest"     = "whisku-text-selftest.txt"
    "--frame-pace-selftest" = "whisku-frame-pace-selftest.txt"
    "--grooming-selftest" = "whisku-grooming-selftest.txt"
    "--placement-selftest" = "whisku-placement-selftest.txt"
}
foreach ($option in $tests.Keys) {
    if (-not (Invoke-SelfTest @($option) $tests[$option])) { $failed += $option }
}

# The look test files are shared with the Mac app, so both apps read look files the same way.
$looks = (Resolve-Path (Join-Path $PSScriptRoot "..\tests\looks")).Path
if (-not (Invoke-SelfTest @("--look-selftest", "`"$looks`"") "whisku-look-selftest.txt")) { $failed += "--look-selftest" }

Write-Host ""
if ($failed.Count -gt 0) {
    Write-Host "==> Failed: $($failed -join ', ')"
    exit 1
}
Write-Host "==> All $($tests.Count + 2) self-tests passed."
exit 0
