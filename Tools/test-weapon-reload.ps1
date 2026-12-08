param([ValidateSet('Debug','Release')][string]$Configuration='Debug')
$ErrorActionPreference='Stop'
$project=Split-Path $PSScriptRoot
$exe=Join-Path (Split-Path $project) "generated/outputs/$Configuration/CG2_Setup.exe"
$results=Join-Path $project 'generated/weapon-reload-tests'
New-Item -ItemType Directory -Force $results | Out-Null
$report=Join-Path $results 'result.txt'
Set-Content -LiteralPath $report -Value 'PENDING'
$process=Start-Process -FilePath $exe -ArgumentList '--weapon-reload-test' -WorkingDirectory $project -WindowStyle Hidden -PassThru
if (!$process.WaitForExit(180000)) {
    Stop-Process -Id $process.Id
    throw 'Weapon reload tests timed out.'
}
$process.Refresh()
$result=Get-Content -LiteralPath $report -Raw
$result
if ($process.ExitCode -ne 0 -or !$result.StartsWith('PASS:')) { throw "Weapon reload tests failed (exit $($process.ExitCode))." }
$destination=Join-Path $results $Configuration
New-Item -ItemType Directory -Force $destination | Out-Null
Get-ChildItem -LiteralPath $results -Filter '*.png' -File | Where-Object {
    $Configuration -eq 'Debug' -or $_.Name -notlike 'showroom-*.png'
} | Copy-Item -Destination $destination
Copy-Item -LiteralPath $report -Destination $destination
