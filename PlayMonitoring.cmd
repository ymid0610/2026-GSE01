@echo off
cd /d "%~dp0"
if not exist "x64\Release\SimpleGame.exe" (
    echo Build SimpleGame.sln in Release x64 first.
    pause
    exit /b 1
)
powershell -NoProfile -Command "try { Invoke-RestMethod http://127.0.0.1:8765/api/health -TimeoutSec 1 | Out-Null; exit 0 } catch { exit 1 }"
if errorlevel 1 start "" "x64\Release\SimpleGame.exe"
start "" "http://127.0.0.1:8765/"
