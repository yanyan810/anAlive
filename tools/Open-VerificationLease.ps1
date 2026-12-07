function Open-VerificationLease([string]$ProjectRoot) {
    $generated = Join-Path $ProjectRoot 'generated'
    New-Item -ItemType Directory -Force -Path $generated | Out-Null
    if ((Get-Item -LiteralPath $generated -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) {
        throw "Verification directory is a reparse point: $generated"
    }
    $path = Join-Path $generated '.storage-verification.lock'
    for ($attempt = 0; $attempt -lt 40; $attempt++) {
        try {
            if ((Test-Path -LiteralPath $path) -and
                ((Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                throw "Verification lease is a reparse point: $path"
            }
            return [IO.File]::Open($path, 'OpenOrCreate', 'Read', 'Read')
        } catch [IO.IOException] {
            if ($attempt -eq 39) { throw }
            Start-Sleep -Milliseconds 25
        }
    }
}
