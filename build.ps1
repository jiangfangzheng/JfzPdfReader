<#
.SYNOPSIS
    Build JfzPdfReader.exe with the local Visual Studio C++ toolchain.

.DESCRIPTION
    Locates Visual Studio through vswhere, sets up the MSVC x64 environment in
    this PowerShell process (no cmd.exe involved) and compiles every .cpp file
    under src\ into build\JfzPdfReader.exe.

    The executable is linked against the PDFium import library that ships in
    third_party\pdfium (chromium/8193, x64) and against the static CRT (/MT),
    so the only runtime file needed next to the exe is pdfium.dll.

.PARAMETER Clean
    Remove the build directory before compiling.

.PARAMETER OutDir
    Directory that receives the finished exe + pdfium.dll (default: output).

.EXAMPLE
    pwsh -File .\build.ps1
    pwsh -File .\build.ps1 -Clean
#>
[CmdletBinding()]
param(
    [switch]$Clean,
    [string]$OutDir = "output"
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$SrcDir = Join-Path $Root 'src'
$BuildDir = Join-Path $Root 'build'
$ObjDir = Join-Path $BuildDir 'obj'
$PdfiumDir = Join-Path $Root 'third_party\pdfium'
$OutPath = Join-Path $Root $OutDir

function Write-Step($text) {
    Write-Host "==> $text" -ForegroundColor Cyan
}

if ($Clean -and (Test-Path $BuildDir)) {
    Remove-Item $BuildDir -Recurse -Force
}
New-Item -ItemType Directory -Force $ObjDir | Out-Null

# ---------------------------------------------------------------- locate VS
Write-Step "Locating Visual Studio"
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vsPath = $null
if (Test-Path $vswhere) {
    $vsPath = & $vswhere -latest -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
        -property installationPath 2>$null
}
if (-not $vsPath) {
    $candidates = @(
        "$env:ProgramFiles\Microsoft Visual Studio\2022\Enterprise",
        "$env:ProgramFiles\Microsoft Visual Studio\2022\Professional",
        "$env:ProgramFiles\Microsoft Visual Studio\2022\Community",
        "$env:ProgramFiles\Microsoft Visual Studio\2022\BuildTools",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2019\Enterprise",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2019\Community",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2019\BuildTools"
    )
    $vsPath = $candidates | Where-Object { Test-Path (Join-Path $_ 'VC\Tools\MSVC') } |
        Select-Object -First 1
}
if (-not $vsPath) {
    throw "Visual Studio with the C++ toolchain was not found. Install 'Desktop development with C++'."
}

$clCandidates = Get-ChildItem (Join-Path $vsPath 'VC\Tools\MSVC') -Directory |
    Sort-Object Name -Descending
$msvcDir = $null
foreach ($candidate in $clCandidates) {
    if (Test-Path (Join-Path $candidate.FullName 'bin\Hostx64\x64\cl.exe')) {
        $msvcDir = $candidate.FullName
        break
    }
}
if (-not $msvcDir) { throw "cl.exe not found under $vsPath." }

$msvcBin = Join-Path $msvcDir 'bin\Hostx64\x64'
$cl = Join-Path $msvcBin 'cl.exe'

# ---------------------------------------------------------------- locate SDK
Write-Step "Locating Windows SDK"
$sdkRoot = "${env:ProgramFiles(x86)}\Windows Kits\10"
if (-not (Test-Path $sdkRoot)) { throw "Windows 10/11 SDK not found at $sdkRoot." }
$sdkVersions = Get-ChildItem (Join-Path $sdkRoot 'Include') -Directory |
    Where-Object { $_.Name -match '^\d+\.\d+\.\d+\.\d+$' } |
    Sort-Object { [version]$_.Name } -Descending
if (-not $sdkVersions) { throw "No Windows SDK include directories found." }
$sdkVer = $sdkVersions[0].Name
$sdkInc = Join-Path $sdkRoot "Include\$sdkVer"
$sdkLib = Join-Path $sdkRoot "Lib\$sdkVer"
$sdkBin = Join-Path $sdkRoot "bin\$sdkVer\x64"
$rc = Join-Path $sdkBin 'rc.exe'

Write-Host "    VS      : $vsPath"
Write-Host "    MSVC    : $msvcDir"
Write-Host "    SDK     : $sdkVer"

# ---------------------------------------------------------------- environment
$env:INCLUDE = @(
    (Join-Path $msvcDir 'include'),
    (Join-Path $sdkInc 'ucrt'),
    (Join-Path $sdkInc 'um'),
    (Join-Path $sdkInc 'shared'),
    (Join-Path $sdkInc 'winrt')
) -join ';'
$env:LIB = @(
    (Join-Path $msvcDir 'lib\x64'),
    (Join-Path $sdkLib 'ucrt\x64'),
    (Join-Path $sdkLib 'um\x64')
) -join ';'
$env:PATH = "$msvcBin;$sdkBin;$env:PATH"

# ---------------------------------------------------------------- resources
Write-Step "Compiling resources"
$resFile = Join-Path $ObjDir 'app.res'
Push-Location $SrcDir
try {
    & $rc /nologo /c65001 "/fo$resFile" 'app.rc'
    if ($LASTEXITCODE -ne 0) { throw "rc.exe failed with exit code $LASTEXITCODE." }
} finally {
    Pop-Location
}

# ---------------------------------------------------------------- compile
Write-Step "Compiling C++ sources"
$sources = Get-ChildItem (Join-Path $SrcDir '*.cpp') | ForEach-Object { $_.FullName }
$exePath = Join-Path $BuildDir 'JfzPdfReader.exe'

$clArgs = @(
    '/nologo'
    '/utf-8'
    '/std:c++17'
    '/EHsc'
    '/O2'
    '/MT'
    '/W3'
    '/permissive-'
    '/DNDEBUG'
    '/DWIN32'
    '/D_WINDOWS'
    '/DUNICODE'
    '/D_UNICODE'
    '/D_WIN32_WINNT=0x0A00'
    '/D_CRT_SECURE_NO_WARNINGS'
    "/I$SrcDir"
    "/I$(Join-Path $PdfiumDir 'include')"
    "/Fo$ObjDir\\"
    "/Fd$(Join-Path $ObjDir 'JfzPdfReader.pdb')"
) + $sources + @(
    $resFile
    '/link'
    '/SUBSYSTEM:WINDOWS'
    '/MACHINE:X64'
    '/OPT:REF'
    '/OPT:ICF'
    "/LIBPATH:$(Join-Path $PdfiumDir 'lib')"
    'pdfium.dll.lib'
    'user32.lib'
    'gdi32.lib'
    'comctl32.lib'
    'comdlg32.lib'
    'shell32.lib'
    'shlwapi.lib'
    'advapi32.lib'
    'ole32.lib'
    'oleaut32.lib'
    'msimg32.lib'
    "/OUT:$exePath"
)

& $cl @clArgs
if ($LASTEXITCODE -ne 0) { throw "cl.exe failed with exit code $LASTEXITCODE." }

# ---------------------------------------------------------------- package
Write-Step "Packaging to $OutPath"
New-Item -ItemType Directory -Force $OutPath | Out-Null
Copy-Item $exePath (Join-Path $OutPath 'JfzPdfReader.exe') -Force
Copy-Item (Join-Path $PdfiumDir 'bin\pdfium.dll') (Join-Path $OutPath 'pdfium.dll') -Force
$licenses = Join-Path $OutPath 'licenses'
New-Item -ItemType Directory -Force $licenses | Out-Null
Copy-Item (Join-Path $PdfiumDir 'LICENSE') (Join-Path $licenses 'pdfium-binaries-LICENSE.txt') -Force
Copy-Item (Join-Path $PdfiumDir 'licenses\pdfium.txt') (Join-Path $licenses 'PDFium-LICENSE.txt') -Force

Write-Step "Done"
Get-ChildItem $OutPath | Select-Object Name, Length | Format-Table -AutoSize
Write-Host ("EXE: " + (Join-Path $OutPath 'JfzPdfReader.exe'))
