# Builds the Windows release on a Windows PC: all plugins (VST3 + the stacks' standalone apps), the tests, one zip per
# plugin and the installer (Inno Setup) in dist\windows. The Windows twin of scripts/build-linux-release.sh.
#
#   powershell -ExecutionPolicy Bypass -File scripts\build-windows-release.ps1
#   powershell -ExecutionPolicy Bypass -File scripts\build-windows-release.ps1 -Publish
#
# -Publish also copies dist\windows to the home server (~/Developing/Moje/diesl-downloads/windows) and deploys
# diesl.cz, like scripts/publish-downloads.sh --from + npm run deploy. It needs passwordless SSH to -Server.
# Without it, copy dist\windows to the Linux PC and run scripts/publish-downloads.sh --from <folder> there.
#
# Needs once (docs/release.md): Visual Studio 2022 or its Build Tools with "Desktop development with C++", CMake,
# Ninja, Git, Python 3 and Inno Setup 6 or 7; the repo cloned with `git clone --recursive`.
# Opens no windows; the tests run in this console.
param(
    [switch]$Publish,
    [string]$Server = "nikolas@nikolas-debian.tail907e3f.ts.net",
    [string]$Version = "",
    [int]$Jobs = 0
)
$ErrorActionPreference = "Stop"
Set-Location (Split-Path -Parent $PSScriptRoot)

function Need($name, $hint) {
    if (-not (Get-Command $name -ErrorAction SilentlyContinue)) { throw "$name not found. $hint" }
}

# --- checks -----------------------------------------------------------------------------------------------------------
Need git "Install Git for Windows."
Need cmake "Install CMake (winget install Kitware.CMake)."
Need ninja "Install Ninja (winget install Ninja-build.Ninja)."
Need python "Install Python 3 (winget install Python.Python.3.13)."
$iscc = @("${env:ProgramFiles(x86)}\Inno Setup 7\ISCC.exe", "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
          "$env:ProgramFiles\Inno Setup 7\ISCC.exe", "$env:LOCALAPPDATA\Programs\Inno Setup 7\ISCC.exe",
          "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw "Inno Setup not found (winget install JRSoftware.InnoSetup)." }
$env:ISCC = "`"$iscc`""

if (git status --porcelain --untracked-files=no) { throw "Commit or stash your changes first: the version names the commit." }
if (-not (Test-Path external\juce\CMakeLists.txt)) { git submodule update --init --recursive }
if (-not $Version) { $Version = "{0}-{1}" -f (Get-Date -Format "yyyy-MM-dd"), (git rev-parse --short=7 HEAD) }
if ($Jobs -le 0) { $Jobs = [Math]::Max(1, [Environment]::ProcessorCount - 2) }

# --- the MSVC environment (cl, link) without a "Developer Command Prompt" ----------------------------------------------
if (-not (Get-Command cl -ErrorAction SilentlyContinue)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { throw "Visual Studio (Build Tools) not found." }
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { throw "Visual Studio has no C++ tools (workload 'Desktop development with C++')." }
    $here = Get-Location
    & "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
    Set-Location $here
}

# --- build, test, pack ------------------------------------------------------------------------------------------------
$started = Get-Date
Write-Host "== Diesl Audio $Version for Windows ($Jobs jobs)"
cmake -S . -B build-windows-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl
if ($LASTEXITCODE) { throw "configure failed" }
cmake --build build-windows-release --parallel $Jobs
if ($LASTEXITCODE) { throw "build failed" }

$env:CI = "1"   # the CPU budgets of the speed tests get CI's headroom; a busy desktop is not a benchmark machine
$env:AMPSTACK_HOME = Join-Path $env:TEMP "diesl-release-tests"
& build-windows-release\plugins\ampstack\AmpStackTests_artefacts\Release\AmpStackTests.exe
if ($LASTEXITCODE) { throw "tests failed" }

if (Test-Path dist\windows) { Remove-Item -Recurse -Force dist\windows }
python scripts\package-plugins.py build-windows-release dist\windows windows $Version
if ($LASTEXITCODE) { throw "packaging failed" }
if (-not (Test-Path dist\windows\diesl-audio-windows-setup.exe)) { throw "the installer was not built" }
$setup = (Get-Item dist\windows\diesl-audio-windows-setup.exe).Length / 1MB
if ($setup -gt 25) { Write-Warning ("installer is {0:N1} MiB, Cloudflare takes 25 MiB at most: split it (docs/release.md)" -f $setup) }
Write-Host ("== dist\windows ready in {0:N0} min, installer {1:N1} MiB" -f ((Get-Date) - $started).TotalMinutes, $setup)

# --- publish ----------------------------------------------------------------------------------------------------------
if (-not $Publish) {
    Write-Host "Publish: copy dist\windows to the Linux PC and run scripts/publish-downloads.sh --from <folder>,"
    Write-Host "or run this script again with -Publish."
    exit 0
}
Need ssh "Windows' OpenSSH client is needed for -Publish."
$dest = "Developing/Moje/diesl-downloads/windows"
ssh -o BatchMode=yes $Server "rm -rf ~/$dest.new && mkdir -p ~/$dest.new"
if ($LASTEXITCODE) { throw "no passwordless SSH to $Server" }
scp -q -r dist\windows\* "${Server}:$dest.new/"
if ($LASTEXITCODE) { throw "copy failed" }
ssh $Server "rm -f ~/$dest.new/*.iss && rm -rf ~/$dest && mv ~/$dest.new ~/$dest && cd ~/Developing/Moje/diesl-web && git pull -q --ff-only && npm run deploy"
if ($LASTEXITCODE) { throw "deploy failed" }
Write-Host "Released: https://diesl.cz/en/music/download/"
