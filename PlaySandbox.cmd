@echo off
cd /d "%~dp0"
if not exist "x64\Release\SimpleGame.exe" (
    echo Build SimpleGame.sln in Release x64 first.
    pause
    exit /b 1
)
start "" "x64\Release\SimpleGame.exe"
