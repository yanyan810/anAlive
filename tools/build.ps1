param([ValidateSet('Debug','Release','Development')][string]$Configuration = 'Debug', [string]$OutputDirectory = '')
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot
$vswhere = "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
# The solution targets v143. Prefer VS2022 to avoid mixing VS18's PDB runtime
# with the older compiler/linker installed alongside it.
$installation = & $vswhere -latest -version '[17.0,18.0)' -requires Microsoft.Component.MSBuild -property installationPath
if (!$installation) { $installation = & $vswhere -latest -requires Microsoft.Component.MSBuild -property installationPath }
$info = [Diagnostics.ProcessStartInfo]::new()
$info.FileName = Join-Path $installation 'MSBuild/Current/Bin/MSBuild.exe'
$logDirectory = Join-Path $projectRoot 'generated/logs/build'
New-Item -ItemType Directory -Force -Path $logDirectory | Out-Null
$logName = "build-$Configuration.log"
$latestLog = Join-Path $logDirectory $logName
$binaryDirectory = Join-Path (Split-Path $projectRoot) "generated/outputs/$Configuration"
if ($OutputDirectory) {
    $outputPath = [IO.Path]::GetFullPath($OutputDirectory)
    if (!$outputPath.StartsWith((Split-Path $projectRoot) + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Output directory must be within the workspace.'
    }
    $binaryDirectory = $outputPath
}
$info.WorkingDirectory = $projectRoot
$info.UseShellExecute = $false
$info.CreateNoWindow = $true
$pathValue = $env:PATH
[void]$info.Environment.Remove('PATH')
[void]$info.Environment.Remove('Path')
$info.Environment['Path'] = $pathValue
$lock = [IO.File]::Open("$latestLog.lock", 'OpenOrCreate', 'ReadWrite', 'None')
try {
    if (Test-Path -LiteralPath $latestLog -PathType Leaf) {
        $stamp = [DateTime]::UtcNow.ToString("yyyyMMdd'T'HHmmssfffffff'Z'", [Globalization.CultureInfo]::InvariantCulture)
        $archive = "build-$Configuration.$stamp-$PID.log"
        try {
            if (Test-Path -LiteralPath "$latestLog.keep") { $logName = $archive }
            else { [IO.File]::Move($latestLog, (Join-Path $logDirectory $archive)) }
        } catch [IO.IOException] {
            $logName = $archive
        }
    }
    $info.Arguments = "CG2_Setup.sln /m:1 /nr:false /p:Configuration=$Configuration /p:Platform=x64 /p:PreferredToolArchitecture=x64 /verbosity:normal /nologo /fl `"/flp:logfile=generated/logs/build/$logName;verbosity=normal`""
    if ($OutputDirectory) { $info.Arguments += ' /p:OutDir="' + $outputPath.TrimEnd('\') + '\\"' }
    $process = [Diagnostics.Process]::Start($info)
    $process.WaitForExit()
    $code = $process.ExitCode
} finally {
    $lock.Dispose()
}
$executable = Join-Path $binaryDirectory 'CG2_Setup.exe'
if ($code -eq 0 -and (Test-Path -LiteralPath $executable -PathType Leaf)) {
    try {
        $cleanup = Start-Process -FilePath $executable -ArgumentList '--storage-auto-cleanup' -WorkingDirectory $projectRoot -WindowStyle Hidden -PassThru
        if (!$cleanup.WaitForExit(30000)) {
            Stop-Process -Id $cleanup.Id
            Write-Warning 'Storage cleanup timed out.'
        }
    } catch {
        Write-Warning "Could not start storage cleanup: $_"
    }
}
exit $code
