param(
    [string]$Version = "3.3.2",
    [switch]$AllowLegacyDll
)

$ErrorActionPreference = "Stop"

$ReleaseDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot   = Split-Path -Parent $ReleaseDir
$StageDir   = Join-Path $ReleaseDir "stage"
$DistDir    = Join-Path $ReleaseDir "dist"
$ArchiveOut = Join-Path $DistDir ("AetheriumHub_v{0}.7z" -f $Version)
$SevenZip   = "C:\Program Files\7-Zip\7z.exe"

if ($Version -ne '3.3.2') { throw "Version mismatch" }
Write-Host "=== Norphy | Aetherium Hub v$Version ===" -ForegroundColor Cyan

if (-not (Test-Path -LiteralPath $SevenZip)) {
    throw "7-Zip not found at $SevenZip"
}

# 1. Validate XML files
foreach ($xmlName in @("info.xml", "ModuleConfig.xml")) {
    $xmlPath = Join-Path $ReleaseDir (Join-Path "fomod" $xmlName)
    if (-not (Test-Path -LiteralPath $xmlPath)) {
        throw "Missing FOMOD XML: $xmlPath"
    }
    [xml](Get-Content -LiteralPath $xmlPath -Raw -Encoding UTF8) | Out-Null
    Write-Host "[OK] XML valid: $xmlName" -ForegroundColor Green
}

# 2. Validate EN/DE JSON parity
$enPath = Join-Path $ReleaseDir "translations\en.json"
$dePath = Join-Path $ReleaseDir "translations\de.json"
$enObj  = Get-Content -LiteralPath $enPath -Raw -Encoding UTF8 | ConvertFrom-Json
$deObj  = Get-Content -LiteralPath $dePath -Raw -Encoding UTF8 | ConvertFrom-Json
$enKeys = @($enObj.PSObject.Properties.Name | Sort-Object)
$deKeys = @($deObj.PSObject.Properties.Name | Sort-Object)
$missingInDe = @($enKeys | Where-Object { $deKeys -notcontains $_ })
$missingInEn = @($deKeys | Where-Object { $enKeys -notcontains $_ })
if ($missingInDe.Count -gt 0 -or $missingInEn.Count -gt 0) {
    throw "Translation parity mismatch! Missing in DE: $($missingInDe -join ', '); Missing in EN: $($missingInEn -join ', ')"
}
Write-Host "[OK] Translations parity valid: $($enKeys.Count) keys in en.json and de.json" -ForegroundColor Green

# 3. Locate compiled Release DLL
$dllCandidates = @(
    (Join-Path $RepoRoot "build\Release\AetheriumHub.dll"),
    (Join-Path $RepoRoot "build\AetheriumHub.dll")
)
if ($AllowLegacyDll) { throw "Legacy payloads cannot be packaged as v3." }

$dllSource = $null
foreach ($cand in $dllCandidates) {
    if (Test-Path -LiteralPath $cand) {
        $dllSource = $cand
        break
    }
}
if (-not $dllSource) {
    throw "Compiled Release DLL not found. Build AetheriumHub v$Version first."
}
Write-Host "[OK] Using DLL: $dllSource" -ForegroundColor Green

# 4. Run unit tests if present
$testCandidates = @(
    (Join-Path $RepoRoot "build\Release\AetheriumHub_Tests.exe"),
    (Join-Path $RepoRoot "build\AetheriumHub_Tests.exe")
)
$testExe = $null
foreach ($t in $testCandidates) {
    if (Test-Path -LiteralPath $t) {
        $testExe = $t
        break
    }
}
if ($testExe) {
    Write-Host "[INFO] Running tests: $testExe" -ForegroundColor Cyan
    & $testExe
    if ($LASTEXITCODE -ne 0) {
        throw "Test executable failed with exit code $LASTEXITCODE"
    }
    Write-Host "[OK] All unit tests passed." -ForegroundColor Green
} else {
    throw "Release test executable missing"
}

# 5. Clean & populate staging directory
if (Test-Path -LiteralPath $StageDir) {
    if ((Get-Item -LiteralPath $StageDir -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Stage must be a regular directory." }
    Remove-Item -LiteralPath $StageDir -Recurse -Force
}
New-Item -ItemType Directory -Path (Join-Path $StageDir "core\SKSE\Plugins") -Force | Out-Null
New-Item -ItemType Directory -Path (Join-Path $StageDir "core\SKSE\Plugins\AetheriumHub\snapshots") -Force | Out-Null
New-Item -ItemType Directory -Path $DistDir -Force | Out-Null

$targetDllName = [System.IO.Path]::GetFileName($dllSource)
if ($AllowLegacyDll -and $targetDllName -eq "UnifiedUIHub.dll") {
    $targetDllName = "AetheriumHub.dll"
}
Copy-Item -LiteralPath $dllSource -Destination (Join-Path $StageDir ("core\SKSE\Plugins\{0}" -f $targetDllName)) -Force
Copy-Item -LiteralPath (Join-Path $ReleaseDir "fomod") -Destination (Join-Path $StageDir "fomod") -Recurse -Force
Copy-Item -LiteralPath (Join-Path $ReleaseDir "options") -Destination (Join-Path $StageDir "options") -Recurse -Force
Copy-Item -LiteralPath (Join-Path $ReleaseDir "translations") -Destination (Join-Path $StageDir "translations") -Recurse -Force
Copy-Item -LiteralPath (Join-Path $ReleaseDir "presets") -Destination (Join-Path $StageDir "presets") -Recurse -Force

foreach ($doc in @("LICENSE", "README.md", "CHANGELOG.md")) {
    $docPath = Join-Path $RepoRoot $doc
    if (Test-Path -LiteralPath $docPath) {
        Copy-Item -LiteralPath $docPath -Destination (Join-Path $StageDir ("core\{0}" -f $doc)) -Force
    }
}

Copy-Item -LiteralPath (Join-Path $RepoRoot "third_party\imgui_docking\LICENSE.txt") -Destination (Join-Path $StageDir "core\LICENSE-ImGui.txt")
Copy-Item -LiteralPath (Join-Path $RepoRoot "third_party\nlohmann\LICENSE.MIT") -Destination (Join-Path $StageDir "core\LICENSE-JSON.txt")

# Keep empty snapshots dir tracked in 7z
Set-Content -LiteralPath (Join-Path $StageDir "core\SKSE\Plugins\AetheriumHub\snapshots\.keep") -Value "" -Encoding ASCII

# 6. Create .7z release archive
$candidate = Join-Path $DistDir ("candidate-" + [guid]::NewGuid().ToString("N") + ".7z")
& $SevenZip a -t7z -mx=9 -mmt=on $candidate (Join-Path $StageDir "*") | Out-Null
if ($LASTEXITCODE -ne 0) {
    throw "7-Zip packaging failed with exit code $LASTEXITCODE"
}
& $SevenZip t $candidate | Out-Null
if ($LASTEXITCODE -ne 0) { throw "Archive integrity check failed" }
if (Test-Path -LiteralPath $ArchiveOut) {
    [IO.File]::Replace($candidate, $ArchiveOut, (Join-Path $RepoRoot ("build\prior-" + [guid]::NewGuid().ToString("N") + ".7z")))
} else {
    [IO.File]::Move($candidate, $ArchiveOut)
}

$item = Get-Item -LiteralPath $ArchiveOut
$hash = (Get-FileHash -LiteralPath $ArchiveOut -Algorithm SHA256).Hash
$fileCount = (Get-ChildItem -LiteralPath $StageDir -Recurse -File).Count

Write-Host ""
Write-Host "=== RELEASE ARCHIVE READY ===" -ForegroundColor Green
Write-Host ("Path      : {0}" -f $item.FullName)
Write-Host ("Size      : {0:N0} bytes ({1:N2} KB)" -f $item.Length, ($item.Length / 1KB))
Write-Host ("Files     : {0}" -f $fileCount)
Write-Host ("SHA-256   : {0}" -f $hash)
