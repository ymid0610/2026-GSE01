@echo off
cd /d "%~dp0.."
"C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" Tests\SimulationTests.vcxproj /p:Configuration=Release /p:Platform=x64 /m /v:minimal
if errorlevel 1 exit /b 1
x64\Tests\MonitoringTests.exe
if errorlevel 1 exit /b 1
node Tests\monitoring-integration.mjs
