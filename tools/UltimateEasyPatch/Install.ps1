[CmdletBinding()]
param(
    [string]$Destination = (Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'Norphy\UltimateEasyPatch'),
    [switch]$NoShortcut
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Assert-UnlinkedPath {
    param([string]$Path)
    while ($Path) {
        if ([IO.File]::Exists($Path) -or [IO.Directory]::Exists($Path)) {
            if ([IO.File]::GetAttributes($Path) -band [IO.FileAttributes]::ReparsePoint) {
                throw "Verknuepfter Pfad nicht erlaubt: $Path"
            }
        }
        $Path = [IO.Path]::GetDirectoryName($Path)
    }
}

function Get-BundleHash {
    param([string]$Path)
    Assert-UnlinkedPath $Path
    if (-not [IO.File]::Exists($Path)) { throw "Datei fehlt: $Path" }
    $stream = [IO.File]::OpenRead($Path)
    try {
        $algorithm = [Security.Cryptography.SHA256]::Create()
        try {
            return [BitConverter]::ToString($algorithm.ComputeHash($stream)).Replace('-', '').ToLowerInvariant()
        } finally { $algorithm.Dispose() }
    } finally { $stream.Dispose() }
}

function Test-Payload {
    param([string]$Directory)
    foreach ($name in $payload) {
        if ((Get-BundleHash (Join-Path $Directory $name)) -cne $expected[$name]) {
            throw "Die SHA-256-Pruefung ist fehlgeschlagen: $name"
        }
    }
}

function Confirm-InstalledBundle {
    param([string]$Directory)
    Assert-UnlinkedPath $Directory
    if ([IO.Directory]::GetFileSystemEntries($Directory).Length -ne $payload.Count) {
        throw "Unerwarteter Inhalt im Zielordner. Die Installation bleibt unveraendert: $Directory"
    }
    Test-Payload $Directory
}

$payload = @(
    'UltimateEasyPatch.exe'
    'UltimateEasyPatch.dll'
    'UltimateEasyPatch.runtimeconfig.json'
    'UltimateEasyPatch.deps.json'
    'README.md'
)
$manifest = Join-Path $PSScriptRoot 'SHA256SUMS.txt'
$bundleId = (Get-BundleHash $manifest).Substring(0, 12)
$expected = @{}
foreach ($line in [IO.File]::ReadAllLines($manifest)) {
    if ($line -cnotmatch '^([0-9a-f]{64})  ([^\\/:\x00-\x1f]+)$') {
        throw 'Ungueltige Zeile in SHA256SUMS.txt.'
    }
    $name = $Matches[2]
    if ($expected.ContainsKey($name)) { throw "Doppelter Eintrag in SHA256SUMS.txt: $name" }
    $expected[$name] = $Matches[1]
}
foreach ($name in $payload) {
    if ($expected.Keys -cnotcontains $name) { throw "Pruefsumme fehlt: $name" }
}
Test-Payload $PSScriptRoot

$programs = if ($env:ProgramW6432) { $env:ProgramW6432 } else { $env:ProgramFiles }
$runtimeFound = $false
foreach ($root in @($env:DOTNET_ROOT_X64, $env:DOTNET_ROOT, (Join-Path $programs 'dotnet'))) {
    if (-not $root) { continue }
    $shared = Join-Path $root 'shared\Microsoft.WindowsDesktop.App'
    if (-not [IO.Directory]::Exists($shared)) { continue }
    foreach ($version in [IO.Directory]::GetDirectories($shared, '8.0.*')) {
        if ([IO.Path]::GetFileName($version) -match '^8\.0\.\d+$' -and [IO.File]::Exists((Join-Path $version 'System.Windows.Forms.dll'))) {
            $runtimeFound = $true
        }
    }
}
if (-not [Environment]::Is64BitOperatingSystem -or -not $runtimeFound) {
    throw 'Bitte zuerst die Microsoft .NET 8 Desktop Runtime fuer Windows x64 installieren.'
}
if ([string]::IsNullOrWhiteSpace($Destination)) { throw 'Zielordner fehlt.' }
$base = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Destination)
if ($base -notmatch '^[A-Za-z]:\\' -or $base.Length -le 3) { throw 'Lokalen Zielordner angeben.' }
Assert-UnlinkedPath $base
$base = [IO.Directory]::CreateDirectory($base).FullName.TrimEnd('\')
$target = Join-Path $base "v0.1.5-$bundleId"
if (-not [IO.Directory]::Exists($target)) {
    $stage = Join-Path $base ('.install-' + [Guid]::NewGuid().ToString('N'))
    [void][IO.Directory]::CreateDirectory($stage)
    foreach ($name in $payload) {
        [IO.File]::Copy((Join-Path $PSScriptRoot $name), (Join-Path $stage $name), $false)
    }
    Confirm-InstalledBundle $stage
    [IO.Directory]::Move($stage, $target)
}
Confirm-InstalledBundle $target
$exe = Join-Path $target 'UltimateEasyPatch.exe'
if (-not $NoShortcut) {
    $menu = [Environment]::GetFolderPath('Programs')
    if (-not $menu) { throw "Startmenue nicht gefunden. Anwendung liegt unter $exe" }
    $shortcut = Join-Path $menu 'Ultimate Easy Patch.lnk'
    Assert-UnlinkedPath $shortcut
    $shell = New-Object -ComObject WScript.Shell
    if ([IO.File]::Exists($shortcut)) {
        $prior = $shell.CreateShortcut($shortcut).TargetPath
        if (-not $prior.StartsWith($base + '\', [StringComparison]::OrdinalIgnoreCase) -or [IO.Path]::GetFileName($prior) -ne 'UltimateEasyPatch.exe') {
            throw "Vorhandene fremde Verknuepfung bleibt erhalten. Anwendung liegt unter $exe"
        }
    }
    $temporary = Join-Path $menu ([Guid]::NewGuid().ToString('N') + '.lnk')
    $link = $shell.CreateShortcut($temporary)
    $link.TargetPath = $exe
    $link.WorkingDirectory = $target
    $link.Description = 'Norphy - Ultimate Easy Patch'
    $link.Save()
    if ([IO.File]::Exists($shortcut)) {
        $previousShortcut = Join-Path $base ('shortcut-backup-' + [Guid]::NewGuid().ToString('N') + '.bak')
        [IO.File]::Replace($temporary, $shortcut, $previousShortcut)
    } else {
        [IO.File]::Move($temporary, $shortcut)
    }
    if ($shell.CreateShortcut($shortcut).TargetPath -ne $exe) { throw 'Startmenue-Verknuepfung konnte nicht geprueft werden.' }
    Write-Host 'Startmenue-Verknuepfung erstellt.'
}
Write-Host 'Ultimate Easy Patch wurde installiert und geprueft.'
Write-Output "InstalledExecutable=$exe"
