# OpenGL 2.5D Sandbox

GLFW 프레임워크를 바탕으로 다시 시작하는 C++ / OpenGL 기술 포트폴리오 프로젝트입니다.
새 세계관과 게임 규칙은 아직 정하지 않았습니다. Blender 모델을 이용한 2.5D 표현,
플레이어 이동, 무한 청크 생성만 기본 콘텐츠로 둡니다.

## 유지하는 기반

- GLFW 창, OpenGL 3.3 Core 컨텍스트, GLEW 초기화
- 60 Hz 고정 업데이트, 키 입력, 창 크기 변경, 최소화/복원, 컨텍스트 종료 순서
- Blender 모델의 깊이 테스트와 인스턴싱, 2.5D 투영
- HDR / bloom / 후처리, 별도 HUD, CPU·GPU 프로파일링

## 객체의 책임과 확장 지점

| 객체 | 책임 | 추후 변경 방법 |
| --- | --- | --- |
| `SimpleGame.cpp` | 창·이벤트·프레임 루프와 씬 수명 관리 | 시작 시 사용할 `Scene` 객체 선택 |
| `Scene` | 업데이트·그리기·입력 인터페이스 | 새 게임씬 클래스로 구현 |
| `ExplorationScene` | 플레이어·카메라·월드와 모델 표현 연결 | 새 규칙과 표현을 조합 |
| `ChunkWorld` | 주변 청크 로드와 먼 청크 해제 | 생성기를 주입해서 사용 |
| `ChunkGenerator` | 좌표별 콘텐츠 생성 인터페이스 | 바이옴·세계관 생성기로 구현 |
| `ProceduralChunkGenerator` | 시드 기반 기본 나무·바위·풀 배치 | 게임 규칙과 독립적인 예제 |
| `BlenderModels` | Blender 런타임 데이터 로딩과 GPU 렌더링 | 모델 카탈로그와 표시 방식을 확장 |
| `Renderer` / `PostProcess` / `RenderProfiler` | HUD·후처리·성능 기록 | 각 기술을 독립적으로 개선 |

씬이 OpenGL 자원을 해제한 후 창을 닫습니다. 씬을 교체할 때에도 현재 컨텍스트에서
`ReleaseGraphics()`를 호출해야 합니다.

## 코드 읽는 순서

1. `SimpleGame/SimpleGame.cpp`의 `main`에서 초기화 → 이벤트·업데이트·렌더링 → 종료 흐름을 봅니다.
2. `Scene.h`에서 모든 씬이 구현하는 공통 함수를 확인합니다.
3. `ExplorationScene.cpp`에서 `UpdatePlayer`, `RenderWorld`, `RenderChunk`, `RenderHud`를 따라갑니다.
4. `ChunkWorld.h/.cpp`에서 생성 규칙(`ChunkGenerator`)과 로드 관리(`ChunkWorld`)의 역할을 비교합니다.
5. `BlenderModels.cpp`의 `Begin → Add/AddResident → Draw`에서 모델 표시 흐름을 봅니다.
6. HUD와 후처리는 `Renderer::BeginOverlay`와 `PostProcess::Composite`에서 확인합니다.

핵심 클래스와 처리 구간에는 한국어 주석을 달았습니다. 각 줄을 반복 설명하기보다
객체가 담당하는 역할, 좌표 변환 이유, 자원 해제 시점처럼 수정할 때 필요한 내용을 적었습니다.

## 무한 맵

16×16 단위 청크를 카메라 주변 반경 2개, 최대 25개 유지합니다. 월드에는 고정된
게임 경계가 없습니다. 동일한 시드와 청크 좌표는 이동·로드 순서에 관계없이 같은
오브젝트를 생성합니다. 음수 좌표도 지원합니다. CPU는 double 좌표를 사용하고,
모델 위치는 카메라 상대 좌표로 GPU에 전달합니다.

현재는 평탄한 Blender 지면과 환경 오브젝트를 이어 붙이는 기반입니다.
청크 편집 내용 저장, 충돌, 높낮이 지형, 비동기 생성은 아직 구현하지 않았습니다.
청크를 벗어나면 생성 결과를 버리므로 나중에 건설·파괴를 추가할 때는 변경 상태를
별도로 저장해야 합니다. 무한은 이동에 따라 계속 생성한다는 뜻이며 수치 표현 범위는 유한합니다.

## 빌드와 실행

Visual Studio 2022 C++ 도구 및 Windows SDK에서 `SimpleGame.sln`을 빌드합니다.

```powershell
.\Tools\Build.ps1 -Configuration Release -Platform x64
.\PlaySandbox.cmd
```

WASD 또는 방향키로 이동합니다. Esc는 종료, F2는 후처리, F3는 비네트,
F4는 주변부 블러, F5는 블룸, F6는 후처리 초기화, F7은 후처리 경로 비교,
`[` / `]`는 노출 조절입니다.

Blender 원본과 런타임 데이터는 `SimpleGame/Assets/Models`에 유지합니다.
기존 에셋 폴더·바이너리 ID의 명칭은 데이터 호환성을 위해 유지하며 새 세계관을 뜻하지 않습니다.
Blender 내보내기 변경 후에는 `node Tools/PrepareBlenderModels.mjs`를 실행하고 다시 빌드합니다.

## 검증

```powershell
.\Tools\TestGlfw.ps1
.\Tools\Build.ps1 -Project Tests/SimulationTests.vcxproj
.\x64\Tests\GlfwInputTests.exe
```

청크 테스트는 같은 테스트 프로젝트를 `-TestName ChunkWorldTests`로 빌드한 뒤
`x64/Tests/ChunkWorldTests.exe`를 실행합니다.
렌더 로그 분석 도구와 해당 Python 테스트도 유지합니다.
`--smoke`, `--window-test`, `--benchmark <frames>`, `--benchmark-moving`, `--vsync <0|1>`을 지원합니다.

기존 생존·정착지·경제·NPC 사회 시스템과 웹 모니터링, 관련 테스트·기획서·리포트는
활성 프로젝트에서 제거했습니다. 정리 직전 소스·에셋·미커밋 변경 패치는
Git에서 제외되는 `.local-backups/before-reset-*.zip`에 보관했습니다.
