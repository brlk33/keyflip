# The CI workflow already compiled both revisions with the same MSVC flags.
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true') { throw 'requires a disposable runner' }
$dir = "$env:LOCALAPPDATA\Programs\keyflip"
foreach ($iteration in 1..3) {
  foreach ($build in @('out/reference/out','out')) {
    if (Test-Path $dir) { throw 'unexpected existing installation' }
    $installer = (Resolve-Path "$build/KeyFlipSetup.exe").Path
    & out/profile.exe $installer "$dir/keyflip.exe"
    if ($LASTEXITCODE) { throw 'process profile failed' }
    $bytes = (Get-ChildItem $dir -File | Measure-Object Length -Sum).Sum
    Write-Host "$build setup_bytes=$((Get-Item $installer).Length) installed_bytes=$bytes"
    Start-Process "$dir/Uninstall.exe" -ArgumentList /S -Wait
    if (Test-Path "$dir/keyflip.exe") { throw 'uninstall failed' }
  }
}
