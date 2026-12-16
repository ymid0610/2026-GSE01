# OpenGL 2.5D Sandbox

GLFW 프레임워크를 바탕으로 다시 시작하는 C++ / OpenGL 기술 포트폴리오 프로젝트입니다.
게임 방향은 [우주 동료 생존 액션 기획서 v0.6](게임기획서_우주동료생존_v0.6.md)을 참고합니다.
현재는 Blender 기반 2.5D 무한 맵 위에서 캐릭터 전환, 동료 AI, 자동 전투, 구조·치료·영입,
조종 승계와 채집·자동 수집·공용 화물을 실행할 수 있습니다. 새 원정 배치와 대원 명부에는
종족별 보정과 2d6 능력치가 표시됩니다.
인원수에 맞춰 가운데 정렬하는 최대 10명의 상단 얼굴 초상화, 대화·음식 선물에 의한 친밀도 해금, 타원 사거리와 이동 탄환,
주변 표면을 밝히는 캠프 조명과 HDR 블룸을 제공합니다.
세부 조작과 현재 구현 범위는 [플레이 안내](SimpleGame/GAMEPLAY.md)를 참고하세요.
6종 본 애니메이션을 연결했습니다. Q는 구르기, C는 열린 창문·낮은 벽·바위 넘기이며,
V → 7 동작 탭에서 구르기·쓰러짐·사격·장애물 넘기·채굴·걷기를 미리 볼 수 있습니다.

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
| `ExplorationScene` / `ExpeditionUi` | 원정 화면 전환·입력 전달·카메라·HUD | UI의 버튼과 클릭 영역이 같은 좌표를 사용하며 게임 규칙은 `GameSession`에 위임 |
| `Character` | 위치·HP·기절/사망·친밀도·마지막 명령 | 플레이어와 AI가 같은 인물 데이터를 사용 |
| `PartyController` | 1~9 / 0 선택·조종 해금·승계·게임오버 | 전환 시 인물 상태를 초기화하지 않음 |
| `GameSession` | 전투·치료 AI·자원 변경·드롭·게임 진행 | OpenGL 없이 테스트 가능 |
| `WorldCollision` / `WorldNavigation` | 이동 충돌·벽의 시야/탄환 차단·장애물 우회 | 같은 장애물 데이터를 이동·전투·길찾기에서 공유 |
| `Inventory` | 음식·물자 수량과 수용량 | 초과 수집과 중복 소비 방지 |
| `IsometricCamera` / `CharacterFacing` | 중앙 추적·투영과 캐릭터 정면 회전 | CPU 판정과 GPU 투영에 같은 설정 사용 |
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
3. `Character`와 `PartyController`에서 인물 상태와 조종권의 차이를 확인합니다.
4. `GameSession::Update`에서 AI → 전투 → 수집 → 승계 흐름을 읽고, 씬의 렌더링과 비교합니다.
5. `ChunkWorld.h/.cpp`에서 생성 규칙(`ChunkGenerator`)과 로드 관리(`ChunkWorld`)의 역할을 비교합니다.
6. `BlenderModels.cpp`의 `Begin → Add/AddResident → Draw`에서 모델 표시 흐름을 봅니다.
7. HUD와 후처리는 `Renderer::BeginOverlay`와 `PostProcess::Composite`에서 확인합니다.

핵심 클래스와 처리 구간에는 한국어 주석을 달았습니다. 각 줄을 반복 설명하기보다
객체가 담당하는 역할, 좌표 변환 이유, 자원 해제 시점처럼 수정할 때 필요한 내용을 적었습니다.

## 무한 맵

16×16 단위 청크를 카메라 주변 반경 2개, 최대 25개 유지합니다. 월드에는 고정된
게임 경계가 없습니다. 동일한 시드와 청크 좌표는 이동·로드 순서에 관계없이 같은
오브젝트를 생성합니다. 음수 좌표도 지원합니다. CPU는 double 좌표를 사용하고,
모델 위치는 카메라 상대 좌표로 GPU에 전달합니다.

현재는 평탄한 Blender 지면과 환경 오브젝트를 이어 붙이는 기반입니다.
나무 줄기·바위·건물 벽에 이동 충돌을 적용하며, 건물 출입구와 실내 바닥은 통과할 수 있습니다.
건물 안에 들어가야 내부가 보이며, 출입구에서 E로 문을 열고 닫습니다. 닫힌 문은 이동과 탄환을 막습니다.
실내 가구는 벽 쪽에 배치하고 출입구 앞 통로를 비워 둡니다.
동료끼리는 서로 통과하고, 소진된 자원은 충돌도 사라집니다.
동료와 적은 장애물을 피해 출입구로 우회하며, 접근 불가 작업은 중단합니다.
건물 벽은 자동 공격의 시야와 이동 중인 탄환을 차단하고, 출입구로는 사격할 수 있습니다.
청크 편집 내용 저장, 높낮이 지형, 비동기 생성은 아직 구현하지 않았습니다.
청크를 벗어나면 원래 배치는 버리지만, `GameSession`은 채집한 자원의 잔량과 드롭·인물을
세션 동안 유지합니다. 파일 저장과 건물 파괴 상태 저장은 아직 구현하지 않았습니다. 무한은 이동에 따라 계속 생성한다는 뜻이며 수치 표현 범위는 유한합니다.

## 빌드와 실행

Visual Studio 2022 C++ 도구 및 Windows SDK에서 `SimpleGame.sln`을 빌드합니다.

```powershell
.\Tools\Build.ps1 -Configuration Release -Platform x64
.\PlaySandbox.cmd
```

첫 화면에서 새 원정을 준비합니다. 호출명·외형·종족을 고르고 8개 능력치와 개인 특성 2개를
확인한 뒤 출발합니다. 원정 HUD에서 초상화를 눌러 인물을 조사하거나 해금된 동료로 전환합니다.
WASD 또는 방향키는 이동, E는 근처 대상의 기본 상호작용, F는 보조 선택(처형·음식 선물)입니다.
H/G는 대기·채집 지시이며 따라오기는 메뉴에서 선택합니다.
Esc 메뉴에서 대원 명부(Tab), 공용 화물(I), 탐사 지도(M), 원정 기록(J), 조작 안내(F1)를 엽니다.
Space는 원정 시간을 멈추고 Esc는 메뉴를 엽니다. 메뉴에서 화면 설정을 바꾸거나 원정을 재개합니다.
V는 모델 기록 보관소, N은 주간·야간 전환입니다.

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

## 플레이어 카메라와 모델 정면

`IsometricCamera`는 몸통 높이를 논리 화면 중앙 `(640, 400)`에 맞춥니다.
창 비율이 달라도 렌더러가 중앙에 배치하는 논리 화면을 기준으로 추적합니다.
화면 밖 판정과 모델 셰이더에는 동일한 카메라 투영 설정을 사용합니다.

현재 활성 Blender GLB의 실제 얼굴은 `+Z`, 배낭은 `-Z` 방향에 있습니다.
이전 OBJ 로더의 정면 규약과 섞지 않습니다.
내보내기 설정의 `export_forward_axis`를 캐릭터 얼굴 방향으로 해석하지 않습니다.
`CharacterFacing::Yaw`는 이 실제 정면과 GLSL 회전행렬을 기준으로 이동 방향을 맞춥니다.
다른 에셋으로 교체할 때는 새 모델의 실제 정면 축부터 확인해야 합니다.

```powershell
.\Tools\Build.ps1 -Project Tests/SimulationTests.vcxproj -TestName IsometricCameraTests
.\x64\Tests\IsometricCameraTests.exe
```

이 테스트는 중앙 추적·큰 좌표·화면 입력 8방향에 대한 모델 정면을 검증합니다.

게임 규칙 회귀 테스트:

```powershell
.\Tools\Build.ps1 -Project Tests/SimulationTests.vcxproj -TestName GameSessionTests
.\x64\Tests\GameSessionTests.exe
```

벽면 가구 배치와 출입구 통로 검증은 `node Tests/BuildingLayoutTests.mjs`로 실행합니다.
닫힌 문 너머의 AI 경로 탐색 부하는 `x64/Tests/GameSessionTests.exe --door-benchmark`로 재현합니다.
동료 8명·적 12명이 있는 상태에서 실내 플레이어를 움직이며 업데이트 시간과 틱당 탐색 횟수를 출력합니다.

적대 인간형은 기절한 뒤 치료·처형을 선택하며, 모든 자동 공격은 의식 있는 대상만 겨냥합니다.
몬스터는 HP 0에서 바로 시체가 됩니다. 전리품은 자동 지급하지 않고 시체를 직접 수색해 얻습니다.
시체는 본래 외형을 눕혀 표시하고 위치·이름·수색 상태를 UI로 함께 표시합니다.

## Blender v2 패키지

[모델 적용 안내](SimpleGame/BLENDER_MODELS.md): 262개 공용 메시, 128개 NPC 외형,
42개 조합 프리팹을 새 런타임 형식으로 연결했습니다. 플레이어·동료·적·장비·드롭·기절/시체와
6개 테마의 환경을 새 모델로 표시합니다. 건물·생물·차량은 월드 배치 및 모델 라이브러리에서도 볼 수 있습니다.

V로 라이브러리를 열고 1~7로 분류, 방향키로 페이지, Q/E로 회전, C로 건물 단면을 전환합니다.
아직 게임 규칙에 연결하지 않은 장비·시설도 이 화면에서 원본 ID와 함께 확인할 수 있습니다.

## 동물 모델 확장

`LostOrbit_Fauna_v1`의 동물 24종과 색상 72종을 적용했습니다. 시작 주변의 사슴·토끼와
각 지역에 맞는 환경 동물을 볼 수 있습니다. V → 6 동물 탭에서 방향키로 전 종류를 확인합니다.
부위 메시 229개는 한 번만 로드하며 원본 모델/색상/부유 높이를 유지합니다.
현재는 정적 환경 배치이며 조련·동물 전투/이동 AI와는 분리합니다.
