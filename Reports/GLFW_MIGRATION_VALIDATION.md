# GLFW 전환 검증 — 2026-11-03

- GLFW 3.5.1 소스·헤더·라이선스·원본 ZIP·MSBuild 프로젝트와 정적 라이브러리 4구성 동봉.
- FreeGLUT 헤더·링크·실행 DLL 의존 제거. GLEW DLL은 아키텍처별 원본에서 출력 폴더로 자동 복사.
- 게임의 렌더러·모델·셰이더·NPC 규칙은 유지. 60Hz 고정 업데이트, GLFW 이벤트 루프 및 기본 VSync 사용.
- 창이 보일 때 기존 FreeGLUT의 1ms 타이머 정밀도 요청과 일치시키며 최소화·종료 시 해제.
- 방향키·F1–F12·문자·Shift 해제·키패드·반복 입력·포커스 초기화 회귀 테스트 통과.
- x64/Win32 × Debug/Release 빌드 및 두 게임 모드의 OpenGL 캡처 확인.
- 홀수 해상도 변경·최소화·복원·GL 리소스 종료 테스트 통과.
- 실제 GLFW 루프에서 210명 NPC·7개 마을·252채 주택 JSON 수신과 시간/sequence 증가 확인.
- Git index의 동봉 파일만 공백이 포함된 새 경로에 복사하여 Release x64 클린 빌드 성공. 별도 작업 디렉터리에서 실행하여 모델 8종·셰이더 로드 및 OpenGL 캡처 성공. 패키지 다운로드 없이 검증했다.

## 성능 비교 방법

Intel Iris Xe / OpenGL 3.3.0 - Build 30.0.100.9836 / MSVC v143 / Release x64 / 1280×800.
드라이버의 실제 RGB 8/8/8, alpha 8, depth 24, stencil 8 포맷은 두 창에서 동일.
변경 전 78c199b의 동일 월드에 비교 전용 고정 프레임 실행을 연결했다.
워밍업 120프레임 + 측정 360프레임, 정지/이동, 각 프레임워크 2회 교차 실행.
CPU render 지표는 비교 모드에서 고정 업데이트 작업도 포함한다.
드로콜(15회), 모델/삼각형 수, 업로드 바이트, 해상도가 각 비교 프레임마다 완전히 일치함을 assertion으로 검증했다.

## 기본 설정 비교

FreeGLUT 16ms 타이머와 GLFW VSync=1. 60Hz 모니터에서 실제 표시 프레임 간격은 약 16.6ms로 유지됐다.
측정값이 모두 더 빠르다는 뜻은 아니다. 일부 CPU/GPU 중간값은 증가했고 프레임 시간 p95는 감소했다.
VSync 대기 및 전력/클럭 상태의 영향을 포함할 수 있으므로 아래 무제한 비교와 함께 해석한다.

| 장면 | 반복 | 프레임워크 | CPU 중앙 ms | GPU 중앙 ms | 프레임 중앙 ms | 프레임 p95 ms |
|---|---:|---|---:|---:|---:|---:|
| stationary | 1 | FreeGLUT | 0.849 | 4.107 | 16.584 | 18.148 |
| stationary | 1 | GLFW | 0.860 | 4.707 | 16.650 | 17.532 |
| moving | 1 | FreeGLUT | 0.671 | 3.793 | 16.539 | 17.888 |
| moving | 1 | GLFW | 0.813 | 4.427 | 16.663 | 17.602 |
| stationary | 2 | FreeGLUT | 0.773 | 4.059 | 16.455 | 17.890 |
| stationary | 2 | GLFW | 0.729 | 4.670 | 16.672 | 17.436 |
| moving | 2 | FreeGLUT | 0.679 | 3.896 | 16.460 | 17.883 |
| moving | 2 | GLFW | 0.876 | 4.434 | 16.718 | 17.601 |

## 무제한 처리량 비교

FreeGLUT idle 렌더링과 GLFW VSync=0. 기본 실행에 없는 개발용 비교 모드다.
서로 다른 실행에서 GPU 클럭 변동이 크므로 작은 백분율 차이를 프레임워크 자체 비용으로 단정하지 않는다.
특히 첫 정지 장면 기준 실행의 GPU 시간이 다른 실행보다 컸다. 이 값을 제거하지 않고 원본 그대로 기록했다.
무제한 이동 프레임 중앙값은 양쪽 약 1.3ms 수준이며 일부 GLFW 실행은 소폭 증가했다.
따라서 모든 환경·지표에서 무저하를 보장한다고 해석하지 않는다. 기본 표시율 유지와 동일 GPU 작업량은 확인했다.

| 장면 | 반복 | 프레임워크 | CPU 중앙 ms | GPU 중앙 ms | 프레임 중앙 ms | 프레임 p95 ms |
|---|---:|---|---:|---:|---:|---:|
| stationary | 1 | FreeGLUT | 0.712 | 3.715 | 4.634 | 6.057 |
| stationary | 1 | GLFW | 0.629 | 1.164 | 1.410 | 2.143 |
| moving | 1 | FreeGLUT | 0.585 | 1.032 | 1.310 | 3.530 |
| moving | 1 | GLFW | 0.549 | 1.032 | 1.297 | 3.242 |
| stationary | 2 | FreeGLUT | 0.657 | 1.044 | 1.302 | 2.597 |
| stationary | 2 | GLFW | 0.569 | 1.056 | 1.331 | 2.882 |
| moving | 2 | FreeGLUT | 0.643 | 1.028 | 1.283 | 2.048 |
| moving | 2 | GLFW | 0.518 | 1.112 | 1.364 | 2.006 |

## 데이터와 재현

- GLFW_PERFORMANCE_PACED.json / GLFW_PERFORMANCE_UNCAPPED.json: 측정 요약.
- GLFW_BENCHMARK_PACED.zip / GLFW_BENCHMARK_UNCAPPED.zip: 프레임·GPU CSV 및 이벤트 원본.
- Tools/BuildFreeGlutBenchmark.ps1, Tools/BenchmarkFrameworks.mjs로 재현.
- 상세 빌드/구성: [GLFW_MIGRATION.md](../SimpleGame/GLFW_MIGRATION.md).
- 동봉 GLFW upstream 코드는 수정하지 않았다. 별도 프로젝트 어댑터와 게임 루프만 변경.
- 테스트는 현재 Windows 장비 기준. Linux/macOS 게임 이식이나 다른 GPU 전체 검증은 포함하지 않음.
