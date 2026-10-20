@echo off
cd /d "%~dp0.."
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /EHsc /std:c++17 /utf-8 /Y- /I SimpleGame Tests\OpenWorldTests.cpp SimpleGame\OpenWorldModel.cpp SimpleGame\SettlementSociety.cpp SimpleGame\SettlementNavigation.cpp /Fe:x64\Release\OpenWorldTests.exe /Fo:x64\Release\ /link /INCREMENTAL:NO
if errorlevel 1 exit /b 1
x64\Release\OpenWorldTests.exe
