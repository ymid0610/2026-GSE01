param(
    [string]$Formatter,
    [switch]$Check
)

$ErrorActionPreference = 'Stop'

if (-not $Formatter)
{
    $command = Get-Command clang-format -ErrorAction SilentlyContinue

    if ($command)
    {
        $Formatter = $command.Source
    }
    else
    {
        $candidates = @(
            "$env:ProgramFiles/Microsoft Visual Studio/2022/Community/VC/Tools/Llvm/x64/bin/clang-format.exe",
            "$env:ProgramFiles/Microsoft Visual Studio/2022/Professional/VC/Tools/Llvm/x64/bin/clang-format.exe",
            "$env:ProgramFiles/Microsoft Visual Studio/2022/Enterprise/VC/Tools/Llvm/x64/bin/clang-format.exe",
            "$env:ProgramFiles/LLVM/bin/clang-format.exe"
        )

        $Formatter = $candidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    }
}

if (-not $Formatter)
{
    throw 'clang-format 19+ is required. Pass its path with -Formatter.'
}

# Do not recurse into Dependencies or build output directories.
$sourceDirectory = Join-Path $PSScriptRoot 'SimpleGame'
$shaderDirectory = Join-Path $sourceDirectory 'Shaders'
$files = @(
    Get-ChildItem -LiteralPath $sourceDirectory -File |
        Where-Object { $_.Extension -in @('.cpp', '.h') }
    Get-ChildItem -LiteralPath $shaderDirectory -File |
        Where-Object { $_.Extension -in @('.vs', '.fs') }
)

$arguments = @('--style=file')

if ($Check)
{
    $arguments += @('--dry-run', '--Werror')
}
else
{
    $arguments += '-i'
}

& $Formatter @arguments @($files.FullName)

if ($LASTEXITCODE -ne 0)
{
    throw "clang-format failed with exit code $LASTEXITCODE."
}

Write-Output ("Formatting {0}: {1} files." -f $(if ($Check) { 'checked' } else { 'applied' }), $files.Count)
