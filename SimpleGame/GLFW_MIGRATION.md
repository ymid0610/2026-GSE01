# GLFW 프레임워크

창과 OpenGL 3.3 Core 컨텍스트는 GLFW가 관리합니다. 기존 Visual Studio 구성과
ThirdParty/GLFW 프로젝트 참조, GLEW, 프레임 버퍼 리사이즈 및 입력 변환을 유지합니다.

- 60 Hz 고정 업데이트와 vsync 설정
- 최소화 중 렌더링·업데이트 중단과 이벤트 대기
- 포커스 상실 및 창 이탈 시 입력 초기화
- 씬과 렌더러 GPU 자원을 컨텍스트 소멸 전에 해제
- `--smoke` 프레임 캡처와 `--window-test` 리사이즈·최소화·복원 확인

`Tools/TestGlfw.ps1 -Matrix`로 Debug/Release 및 x64/x86 구성을 확인할 수 있습니다.
이전 정착지 모니터링 옵션은 제거했습니다. 전체 구조는 루트 README.md를 참고하세요.
