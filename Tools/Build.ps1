param(
    [ValidateSet('Debug','Release')][string]$Configuration = 'Release',
    [ValidateSet('x64','x86')][string]$Platform = 'x64',
    [string]$Project = 'SimpleGame.sln',
    [string]$OutputDirectory,
    [ValidateSet('GlfwInputTests','ChunkWorldTests','IsometricCameraTests','GameSessionTests')][string]$TestName
)
$ErrorActionPreference='Stop'
$workspace=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$msbuild=Get-Command MSBuild.exe -ErrorAction SilentlyContinue
if($msbuild) { $executable=$msbuild.Source }
else
{
    $programFiles=[Environment]::GetEnvironmentVariable('ProgramFiles(x86)')
    $vswhere=Join-Path $programFiles 'Microsoft Visual Studio/Installer/vswhere.exe'
    if(-not(Test-Path -LiteralPath $vswhere)) { throw 'Install Visual Studio 2022 Desktop development with C++ and Windows SDK.' }
    $executable=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
    if(-not $executable) { throw 'MSBuild C++ tools not found.' }
}
$projectPath=if([IO.Path]::IsPathRooted($Project)){$Project}else{Join-Path $workspace $Project}
$targetPlatform=if($Platform -eq 'x86' -and [IO.Path]::GetExtension($projectPath) -ne '.sln'){'Win32'}else{$Platform}
$arguments=@($projectPath,"/p:Configuration=$Configuration","/p:Platform=$targetPlatform",'/m','/v:minimal')
if($OutputDirectory) { $arguments+="/p:OutDir=$([IO.Path]::GetFullPath($OutputDirectory))/" }
if($TestName) { $arguments+="/p:TestName=$TestName" }
& $executable @arguments
if($LASTEXITCODE -ne 0) { throw "Build failed: $LASTEXITCODE" }