$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
if (!(Test-Path -LiteralPath $vswhere)) { throw 'Visual Studio Installer (vswhere.exe) not found.' }
$install = & $vswhere -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$install) { throw 'Visual Studio x64 C++ toolchain not found.' }
$vcvars = Join-Path $install 'VC/Auxiliary/Build/vcvars64.bat'
if (!(Test-Path -LiteralPath $vcvars)) { throw "Missing x64 toolchain setup: $vcvars" }
$testDir = Join-Path $root 'generated/enemy-special-tests'
New-Item -ItemType Directory -Force -Path $testDir | Out-Null
$info = [Diagnostics.ProcessStartInfo]::new()
$info.FileName = $env:ComSpec
$info.Arguments = '/d /s /c ""' + $vcvars + '" >nul && cl /nologo /std:c++20 /EHsc /W4 /WX /utf-8 "' +
    (Join-Path $root 'tests/EnemySpecialTests.cpp') + '" /Fe:EnemySpecialTests.exe && EnemySpecialTests.exe"'
$info.WorkingDirectory = $testDir
$info.UseShellExecute = $false
$info.CreateNoWindow = $true
$info.RedirectStandardOutput = $true
$info.RedirectStandardError = $true
$pathValue = $env:PATH
[void]$info.Environment.Remove('PATH')
[void]$info.Environment.Remove('Path')
$info.Environment['Path'] = $pathValue
$proc = [Diagnostics.Process]::Start($info)
$output = $proc.StandardOutput.ReadToEndAsync()
$errorText = $proc.StandardError.ReadToEndAsync()
$proc.WaitForExit()
$output.Result
if ($errorText.Result) { [Console]::Error.WriteLine($errorText.Result) }
exit $proc.ExitCode
