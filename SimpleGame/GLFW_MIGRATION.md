# FreeGLUT → GLFW 전환 / 오프라인 Windows 빌드

## 구성과 의존성

GLFW 3.5.1을 ThirdParty/GLFW에 고정하여 동봉한다.
공식 소스와 헤더·라이선스·CMake 파일을 유지하고, 별도 GLFW.vcxproj로 Windows 정적 라이브러리를 빌드한다.
SimpleGame.vcxproj의 ProjectReference가 현재 플랫폼·구성에 맞는 라이브러리를 자동 빌드/링크한다.

- ThirdParty/GLFW/glfw-3.5.1/: 수정하지 않은 업스트림 전체 소스.
- ThirdParty/GLFW/glfw-3.5.1-source.zip: 원본 소스 압축 및 README의 SHA-256.
- ThirdParty/GLFW/GLFW.vcxproj: 이 프로젝트의 MSBuild 어댑터.
- ThirdParty/GLFW/lib/{Win32,x64}/{Debug,Release}/glfw3.lib: 커밋에 포함하는 정적 라이브러리 4개.
- SimpleGame/Dependencies: 기존 GLEW 헤더·아키텍처별 import library.
- Dependencies/Win32/glew32.dll, Dependencies/x64/glew32.dll: 빌드 후 자동 복사되는 정식 런타임 원본.

GLFW DLL, FreeGLUT DLL, 패키지 매니저, CMake 설치, 인터넷 다운로드는 실행/빌드에 필요하지 않다.
정적 GLFW는 로컬 MSVC로 다시 빌드할 수 있다. Debug는 /MDd·내장 디버그 심볼, Release는 /MD·최적화를 사용한다.
기존 GLEW의 .lib/DLL을 유지하여 기존 정적 GLEW와 CRT가 충돌하는 문제를 피했다.
게임의 MSVC 런타임은 일반적인 Visual C++ 2015–2022 재배포 패키지 또는 Visual Studio 설치에서 제공된다.

지원 범위는 Windows x64/x86이다. GDI 폰트·Winsock 등 기존 Windows 전용 구현은 유지한다.
GLFW의 이식성이 게임 전체의 Linux/macOS 이식을 뜻하지는 않는다.

## 다른 PC에서 빌드

Visual Studio 2022의 Desktop development with C++와 Windows SDK가 필요하다.
저장소를 복제한 후 SimpleGame.sln을 열고 Debug/Release 및 x64/x86을 선택하여 빌드한다.
별도 include/lib 경로 설정 없이 동봉 파일을 사용한다.
x86은 솔루션 플랫폼 이름이며 .vcxproj 직접 빌드에서는 Win32다.

프로젝트 루트:

    powershell -NoProfile -ExecutionPolicy Bypass -File Tools/Build.ps1
    powershell -NoProfile -ExecutionPolicy Bypass -File Tools/Build.ps1 -Configuration Debug -Platform x86

Build.ps1은 PATH 또는 vswhere로 MSBuild를 찾으며 개인 PC의 Visual Studio 절대 경로를 저장하지 않는다.
실행파일, GLEW DLL, Shaders, Assets/Models, Monitoring이 출력 폴더에 함께 배치된다.
출력 폴더만 다른 Windows PC로 복사하여 실행할 수도 있다. 해당 PC는 OpenGL 3.3 드라이버와 MSVC 런타임이 필요하다.

## 루프와 입력

- glfwCreateWindow: OpenGL 3.3 Core, RGBA8, 깊이 24, 기존 렌더러·모델·후처리 유지.
- glfwPollEvents와 키/프레임버퍼/최소화/포커스/커서 콜백.
- 게임 업데이트는 기존처럼 1/60초 고정 스텝. 지연 dt는 기존 0.1초 제한.
- 기본 glfwSwapInterval(1), 즉 VSync. 별도의 16ms 타이머 대기를 더하지 않는다.
- 기존 FreeGLUT과 같은 1ms Windows 타이머 정밀도 요청을 창이 보이는 동안만 유지한다. 최소화·종료 시 timeEndPeriod로 해제한다.
- 최소화 시 렌더링 생략 + glfwWaitEventsTimeout으로 쉬면서 NPC와 모니터링을 계속 갱신한다.
- 포커스/커서 이탈과 최소화 시 키 상태 초기화. OS 키 반복은 무시한다.
- 실제 프레임버퍼 픽셀 크기로 리사이즈하여 DPI와 창 크기 차이를 반영한다.
- 종료는 GL 객체·GPU 타이머·모니터링 정리 → 창 파괴 → glfwTerminate 순서.
- GameInput.h는 엔진 내부 키 값, GlfwInput.h는 GLFW 물리 키와의 변환 및 키 해제 기록이다.
- GLFW의 방향키 코드는 연속 번호가 아니므로 명시적으로 내부 Left/Up/Right/Down에 매핑한다.
- Shift를 먼저 떼더라도 '+'를 누른 원래 키의 해제를 일치시켜 stuck key를 방지한다.
- 게임·사냥·거래·이주·우편·모니터링과 F1–F8/노출 조절 기능을 유지한다.

## 실행 옵션

    SimpleGame.exe --smoke --no-monitor
    SimpleGame.exe --window-test --no-monitor
    SimpleGame.exe --smoke --quarry --no-monitor
    SimpleGame.exe --vsync 0
    SimpleGame.exe --benchmark 360 --benchmark-moving --no-monitor

--window-test는 홀수 해상도 변경·최소화·복원·원래 해상도 복귀 및 90프레임 캡처 후 종료한다.
BMP 캡처는 실제 픽셀 크기와 행 패딩을 계산한다.
--benchmark는 120프레임 워밍업 후 지정 프레임을 측정하고, 프레임당 동일한 1/60초 시뮬레이션으로 비교한다.
기본 benchmark VSync는 0이다. 일반 실행의 기본 VSync는 1이며 비교 시 --vsync 1을 명시할 수 있다.
--benchmark-moving은 정해진 프레임마다 좌우 이동을 전환한다. NPC·카메라·업로드 작업을 동일하게 유지한다.

## 검증 재현

    powershell -NoProfile -ExecutionPolicy Bypass -File Tools/TestGlfw.ps1 -Matrix
    msbuild Tests/SimulationTests.vcxproj /p:Configuration=Release /p:Platform=x64 /p:TestName=GlfwInputTests
    x64/Tests/GlfwInputTests.exe
    node Tests/glfw-runtime.mjs

FreeGLUT 성능 기준은 로컬 Git의 변경 전 78c199b를 별도 폴더에 꺼내는 개발 전용 도구로 재현한다.
Tools/Baselines/FreeGlutBenchmark.cpp는 비교 전용이며 게임 빌드에는 포함하지 않는다.

    powershell -NoProfile -ExecutionPolicy Bypass -File Tools/BuildFreeGlutBenchmark.ps1
    node Tools/BenchmarkFrameworks.mjs x64/Tests/FreeGLUTBaseline/x64/Release/SimpleGame.exe x64/Release/SimpleGame.exe --uncapped

측정은 120 워밍업 + 360 샘플, 정지/이동 장면, FreeGLUT/GLFW 교차 2회다.
드로콜·정적/동적 업로드·모델/삼각형 수·해상도를 각 프레임마다 비교한다.
프레임 제한이 있는 비교에서는 FreeGLUT 16ms 타이머와 GLFW 기본 VSync=1을 사용한다.
무제한 비교에서는 FreeGLUT idle 표시와 GLFW VSync=0을 사용하여 처리량을 따로 확인한다.
보고서의 CPU render 측정은 비교 모드에서 고정 업데이트 작업도 포함한다.
GPU 전력/클럭, 다른 프로세스, 드라이버, 창 합성 때문에 단일 실행의 CPU/GPU 시간은 변동한다.
실제 측정 결과와 제한은 Reports/GLFW_MIGRATION_VALIDATION.md와 JSON 데이터를 참고한다.

## 참고 및 라이선스

- 공식 다운로드: https://www.glfw.org/download.html
- 공식 소스: https://github.com/glfw/glfw/releases/tag/3.5.1
- 헤더/링크: https://www.glfw.org/docs/latest/build_guide.html
- 이벤트/키: https://www.glfw.org/docs/latest/input_guide.html
- 창/프레임버퍼/VSync: https://www.glfw.org/docs/latest/window_guide.html
- GLFW 라이선스: ThirdParty/GLFW/glfw-3.5.1/LICENSE.md
- 기존 GLEW 고지: SimpleGame/Dependencies/GLEW_LICENSE.txt
Windows 타이머 요청의 범위/해제 규칙: https://learn.microsoft.com/en-us/windows/win32/api/timeapi/nf-timeapi-timebeginperiod
