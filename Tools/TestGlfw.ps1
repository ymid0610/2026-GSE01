param([switch]$Matrix)
$ErrorActionPreference='Stop'
$workspace=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$cases=@(@{Configuration='Release';Platform='x64'})
if($Matrix){$cases+=@(@{Configuration='Debug';Platform='x64'},@{Configuration='Release';Platform='x86'},@{Configuration='Debug';Platform='x86'})}
$logs=Join-Path $workspace 'x64/Tests/GlfwValidation'
New-Item -ItemType Directory -Path $logs -Force | Out-Null
foreach($item in $cases)
{
    $configuration=$item.Configuration;$platform=$item.Platform
    & (Join-Path $PSScriptRoot 'Build.ps1') -Configuration $configuration -Platform $platform
    $relative=if($platform -eq 'x64'){"x64/$configuration/SimpleGame.exe"}else{"$configuration/SimpleGame.exe"}
    $executable=Join-Path $workspace $relative
    Push-Location $logs
    try
    {
        foreach($mode in @('colony','quarry'))
        {
            $arguments=@('--smoke','--no-monitor')
            if($mode -eq 'quarry'){$arguments+='--quarry'}
            $tag="$platform-$configuration-$mode"
            & $executable @arguments > "$tag.log" 2> "$tag-error.log"
            if($LASTEXITCODE -ne 0){throw "Runtime failed: $tag"}
            if(-not(Select-String -LiteralPath "$tag.log" -Pattern 'OpenGL frame captured: OK' -Quiet)){throw "No frame: $tag"}
        }
    }
    finally { Pop-Location }
}
$executable=Join-Path $workspace 'x64/Release/SimpleGame.exe'
Push-Location $logs
try
{
    & $executable --window-test --no-monitor > 'window-test.log' 2> 'window-test-error.log'
    if($LASTEXITCODE -ne 0){throw 'GLFW window lifecycle test failed.'}
    if(-not(Select-String -LiteralPath 'window-test.log' -Pattern '\[WindowTest\] PASS' -Quiet)){throw 'Window lifecycle result missing.'}
}
finally{Pop-Location}
Write-Output 'PASS: GLFW builds, both modes, render capture, resize, iconify/restore, GL cleanup'
