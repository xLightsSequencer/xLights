# Signs one file with Azure Trusted Signing (Kulp Lights LLC). ISCC calls this
# through the "trusted" Sign Tool (see the SignTool directive in
# xLights_4_64bit_VS.iss) so Inno Setup can sign the files only it can sign:
# the setup program it unpacks to %TEMP%\is-*.tmp\*.tmp, the uninstaller, and
# the finished installer. Signing the installer after ISCC leaves the first two
# unsigned, and Smart App Control blocks the unsigned .tmp (#7548).
#
# Needs the ArtifactSigning PowerShell module and an Azure login, both of which
# the workflow's earlier azure/login and artifact-signing-action steps provide.
param(
    [Parameter(Mandatory = $true)][string]$File
)
$ErrorActionPreference = 'Stop'

Import-Module ArtifactSigning

$params = @{
    Endpoint               = 'https://eus.codesigning.azure.net/'
    CodeSigningAccountName = 'kulplightssigning'
    CertificateProfileName = 'kulplights-public'
    Files                  = $File
    FileDigest             = 'SHA256'
    TimestampRfc3161       = 'http://timestamp.acs.microsoft.com'
    TimestampDigest        = 'SHA256'
}
Invoke-ArtifactSigning @params

$sig = Get-AuthenticodeSignature -FilePath $File
if ($sig.Status -ne 'Valid') {
    Write-Error "Signing $File failed: signature status is $($sig.Status)"
    exit 1
}
exit 0
