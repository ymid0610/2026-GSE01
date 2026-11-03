param([string]$Revision='78c199b')
$ErrorActionPreference='Stop'
$workspace=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$destination=Join-Path $workspace 'x64/Tests/FreeGLUTBaseline'
New-Item -ItemType Directory -Path $destination -Force | Out-Null
$archive=Join-Path $destination 'source.zip'
& git -C $workspace archive --format=zip "--output=$archive" $Revision SimpleGame SimpleGame.sln Debug Release x64
if($LASTEXITCODE -ne 0) { throw "Baseline revision $Revision is not available in local Git history." }
Expand-Archive -LiteralPath $archive -DestinationPath $destination -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'Baselines/FreeGlutBenchmark.cpp') -Destination (Join-Path $destination 'SimpleGame/SimpleGame.cpp')
& (Join-Path $PSScriptRoot 'Build.ps1') -Project (Join-Path $destination 'SimpleGame.sln') -Configuration Release -Platform x64
Write-Output (Join-Path $destination 'x64/Release/SimpleGame.exe')