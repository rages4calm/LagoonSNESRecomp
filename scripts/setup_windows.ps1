param([Parameter(Mandatory=$true)][string]$Rom)
# Prepare the ROM-free prebuilt package. No downloads, compiler or global installs.
$ErrorActionPreference = 'Stop'
$env:PSModulePath = Join-Path $PSHOME 'Modules'
Import-Module (Join-Path $PSHOME 'Modules/Microsoft.PowerShell.Utility/Microsoft.PowerShell.Utility.psd1') -Force
$ProjectRoot = Split-Path $PSScriptRoot -Parent
$ExpectedRom = '46c811f0cacffe8f20e1d63072d25d7c47e9bb3fd5124851fd05aca9884d21fb'
$Rom = (Resolve-Path -LiteralPath $Rom).Path
if ((Get-Item -LiteralPath $Rom).Length -ne 1048576 -or (Get-FileHash -LiteralPath $Rom -Algorithm SHA256).Hash.ToLowerInvariant() -ne $ExpectedRom) {
    throw 'Select the clean, unheadered 1 MiB Lagoon USA ROM. Patched or different revisions are unsupported.'
}
$ContractPath = Join-Path $ProjectRoot 'windows-preview.json'
if (!(Test-Path -LiteralPath $ContractPath)) { throw 'Run this from the complete extracted Windows package.' }
$Contract = Get-Content -LiteralPath $ContractPath -Raw | ConvertFrom-Json
if ($Contract.mode -ne 'prebuilt-own-rom') { throw 'This setup requires the playable Windows package.' }
foreach ($Name in @('native_cpu','native_only_default')) {
    if ($Contract.PSObject.Properties.Name -contains $Name -and $Contract.$Name -isnot [bool]) {
        throw "Invalid native build policy in package contract: $Name"
    }
}
if ($Contract.native_only_default -eq $true -and $Contract.native_cpu -ne $true) {
    throw 'Strict native package is missing native CPU execution.'
}
foreach ($File in $Contract.files.PSObject.Properties) {
    $Path = Join-Path $ProjectRoot $File.Name
    if (!(Test-Path -LiteralPath $Path) -or (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $File.Value) { throw "Package file missing or changed: $($File.Name). Extract the original package again." }
}
$Local = Join-Path $ProjectRoot 'local'
$ReadyPath = Join-Path $Local 'setup-ready.json'
$Exe = Join-Path $ProjectRoot 'game/LagoonSNESRecomp.exe'
$Config = Join-Path $Local 'config.ini'
$Upgrade = $false
if (Test-Path -LiteralPath $ReadyPath) {
    $Ready = Get-Content -LiteralPath $ReadyPath -Raw | ConvertFrom-Json
    # The settings beside this script count, not the recorded path: the folder may have been moved, or local/ copied here.
    $HasConfig = Test-Path -LiteralPath $Config
    $SameFolder = $Ready.executable -and [IO.Path]::GetFullPath($Ready.executable) -ieq [IO.Path]::GetFullPath($Exe)
    if ($Ready.package -eq $Contract.package -and $Ready.game_sha256 -eq $Contract.game_sha256 -and $HasConfig -and $SameFolder) {
        Write-Output 'Setup already complete. Existing settings and saves were preserved.'; exit 0
    }
    # An earlier Companion release set up this folder and the package was updated
    # with a changed engine, or its local/ now lives in another folder. Same
    # generated program, settings present: refresh the receipt and the
    # package-managed local copies below, keeping settings and saves.
    $Upgrade = $HasConfig -and $Ready.package -match '^Lagoon-Companion-\d+\.\d+\.\d+-win-x64$' -and
        $Ready.generated_manifest_sha256 -eq $Contract.generated_manifest_sha256
    if (!$Upgrade) { throw 'Existing setup belongs to another package or is incomplete. Extract into a fresh folder; existing saves were preserved.' }
}
# Local copies that earlier releases shipped, by package path. Only these exact
# files are replaced during an in-place update; anything else is the user's.
$PreviouslyShipped = @{
    'game/assets/shaders/lagoon-mmpx.glsl'  = @('36908b29d5d76b7da75eeee0a59427f539279750bbb12dacb0a45b0ae5b61c9d')
    'game/assets/shaders/lagoon-mmpx.glslp' = @('1f3b7488ba3506c46470b754500e4f38d4d826dfb09dd37333d1bf362c3f63d2')
}
New-Item -ItemType Directory -Path $Local -Force | Out-Null
# Only tiny, reviewed shader/catalog files are copied. Never copy a ROM, save,
# generated program or executable. Runtime state lives in local/, outside game/.
foreach ($File in $Contract.files.PSObject.Properties) {
    if ($File.Name.StartsWith('game/assets/shaders/') -or $File.Name.StartsWith('game/mods/preloaded/packages/')) {
        $Relative = $File.Name.Substring(5)
        $Destination = Join-Path $Local $Relative
        if (Test-Path -LiteralPath $Destination) {
            $Existing = (Get-FileHash -LiteralPath $Destination -Algorithm SHA256).Hash.ToLowerInvariant()
            if ($Existing -ne $File.Value) {
                if (!$Upgrade -or $PreviouslyShipped[$File.Name] -notcontains $Existing) { throw "Existing local catalog/shader differs: $Relative. Extract into a fresh folder; no local files were overwritten." }
                Copy-Item -LiteralPath (Join-Path $ProjectRoot $File.Name) -Destination $Destination -Force
            }
        } else {
            New-Item -ItemType Directory -Path (Split-Path $Destination -Parent) -Force | Out-Null
            Copy-Item -LiteralPath (Join-Path $ProjectRoot $File.Name) -Destination $Destination
        }
    }
}
if (!(Test-Path -LiteralPath $Config)) { Copy-Item -LiteralPath (Join-Path $ProjectRoot 'scripts/preview-default.ini') -Destination $Config }
New-Item -ItemType Directory -Path (Join-Path $Local 'saves') -Force | Out-Null
$Ready = @{package=$Contract.package; executable=$Exe; config=$Config; rom=$Rom; game_sha256=$Contract.game_sha256; generated_manifest_sha256=$Contract.generated_manifest_sha256; native_cpu=($Contract.native_cpu -eq $true); native_only_default=($Contract.native_only_default -eq $true)}
$Temp = Join-Path $Local 'setup-ready.tmp'
$Ready | ConvertTo-Json | Set-Content -LiteralPath $Temp -Encoding UTF8
Move-Item -LiteralPath $Temp -Destination $ReadyPath -Force
if ($Upgrade) { Write-Output 'Updated game setup. Existing settings and saves were preserved. Return to Companion and press Play.' }
else { Write-Output 'Setup complete. Return to Companion and press Play.' }
