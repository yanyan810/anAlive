function Remove-GeneratedDirectory([string]$Root, [string]$Directory) {
    if (!(Test-Path -LiteralPath $Directory -PathType Container)) { return }

    $rootPath = (Resolve-Path -LiteralPath $Root).Path.TrimEnd('\')
    $target = (Resolve-Path -LiteralPath $Directory).Path
    if (!$target.StartsWith($rootPath + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw "Generated directory is outside its root: $target"
    }

    $current = $target
    while ($true) {
        if ((Get-Item -LiteralPath $current -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "Generated directory contains a reparse point: $current"
        }
        if ($current -eq $rootPath) { break }
        $current = Split-Path $current
    }
    if (Get-ChildItem -LiteralPath $target -Recurse -Force |
        Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint } |
        Select-Object -First 1) {
        throw "Generated directory contains a reparse point: $target"
    }
    Remove-Item -LiteralPath $target -Recurse -Force -ErrorAction Stop
}
