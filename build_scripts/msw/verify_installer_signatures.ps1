# Checks that everything a user's machine runs from the installer carries a
# valid signature: the installer itself, the setup program it unpacks to
# %TEMP%\is-*.tmp\*.tmp, and every .exe/.dll it installs (including the
# uninstaller). Smart App Control blocks an unsigned file that has no
# reputation yet, so an unsigned one breaks a release on its first days (#7548,
# #7044). Does a silent install to a scratch folder, then uninstalls it.
param(
    [Parameter(Mandatory = $true)][string]$Installer
)
$ErrorActionPreference = 'Stop'
$failures = [System.Collections.Generic.List[string]]::new()

function Test-Signed([string]$Path, [string]$What) {
    # The loader may still be writing the unpacked setup program: retry while
    # the file is locked.
    $sig = $null
    for ($i = 0; -not $sig; $i++) {
        try {
            $sig = Get-AuthenticodeSignature -FilePath $Path
        } catch {
            if ($i -ge 100) { throw }
            Start-Sleep -Milliseconds 100
        }
    }
    $subject = if ($sig.SignerCertificate) { $sig.SignerCertificate.Subject } else { '' }
    "{0,-10} {1}  {2}" -f $sig.Status, $What, $subject
    if ($sig.Status -ne 'Valid') {
        $failures.Add("$What ($($sig.Status))")
    }
}

$Installer = (Resolve-Path $Installer).Path
Test-Signed $Installer (Split-Path $Installer -Leaf)

$tempRoot = [System.IO.Path]::GetTempPath()
$scratch = if ($env:RUNNER_TEMP) { $env:RUNNER_TEMP } else { $tempRoot }
$installDir = Join-Path $scratch 'xlights-signcheck'
$before = @(Get-ChildItem $tempRoot -Directory -Filter 'is-*.tmp' -ErrorAction SilentlyContinue | ForEach-Object FullName)

$proc = Start-Process -FilePath $Installer -PassThru -ArgumentList @(
    '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/NOICONS', '/TASKS=', "/DIR=`"$installDir`"")

# The loader unpacks the setup program, runs it and deletes it when it exits,
# so catch it while the install is running.
$setupTmp = $null
$deadline = (Get-Date).AddSeconds(60)
while (-not $setupTmp -and (Get-Date) -lt $deadline -and -not $proc.HasExited) {
    $setupTmp = Get-ChildItem $tempRoot -Directory -Filter 'is-*.tmp' -ErrorAction SilentlyContinue |
        Where-Object { $before -notcontains $_.FullName } |
        ForEach-Object { Get-ChildItem $_.FullName -Filter '*.tmp' -File -ErrorAction SilentlyContinue } |
        Select-Object -First 1
    if (-not $setupTmp) { Start-Sleep -Milliseconds 100 }
}
try {
    if ($setupTmp) {
        Test-Signed $setupTmp.FullName "unpacked setup program ($($setupTmp.Name))"
    } else {
        $failures.Add('unpacked setup program (never seen in %TEMP%)')
    }
    if (-not $proc.WaitForExit(15 * 60 * 1000)) {
        throw 'Silent install did not finish within 15 minutes'
    }
} finally {
    if (-not $proc.HasExited) {
        Get-Process | Where-Object { $_.Path -and $_.Path.StartsWith($tempRoot, 'OrdinalIgnoreCase') -and $_.Path -like '*\is-*.tmp\*' } |
            Stop-Process -Force -ErrorAction SilentlyContinue
        $proc | Stop-Process -Force -ErrorAction SilentlyContinue
    }
}
if ($proc.ExitCode -ne 0) {
    throw "Silent install failed with exit code $($proc.ExitCode)"
}

Get-ChildItem $installDir -Recurse -File -Include '*.exe', '*.dll' | ForEach-Object {
    Test-Signed $_.FullName $_.FullName.Substring($installDir.Length + 1)
}

$uninstaller = Get-ChildItem $installDir -Filter 'unins*.exe' | Select-Object -First 1
if ($uninstaller) {
    Start-Process -FilePath $uninstaller.FullName -Wait -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART'
}

if ($failures.Count -gt 0) {
    Write-Error ("Not validly signed:`n  " + ($failures -join "`n  "))
    exit 1
}
'All installer files are validly signed.'
