# Actor / SceneGraph 구조

`LevelOne`은 입력과 레벨 진행을 조율한다. 화면에 배치되는 월드 객체는 `Actor` 파생 객체로 생성하며,
`SceneGraph`가 `unique_ptr`로 소유한다. 임시 렌더 목록용 객체와 별도 데이터 벡터는 제거했다.
타일의 blocked 데이터와 BFS 거리장은 충돌/경로 탐색용 데이터이며 별도 렌더 객체가 아니다.

## 책임

- `Actor.h/.cpp`: ID, 이름, 로컬/월드 위치, 부모 관계, 활성/표시 상태, Update/Render, 삭제 요청.
- `SceneGraph.h/.cpp`: 생성, 계층 이동, 타입별 조회, 순회, 레이어와 깊이 정렬, 자식 수명 관리.
- `LevelActors.h/.cpp`: 플레이어, 무기, 적, 체력바, 자원, 발사체, 드랍, 파티클, 타일, 스프라이트.
- `LevelOne.cpp`: 입력, 프레임 순서, SceneGraph 갱신과 월드/오버레이 렌더링 진입점.
- `LevelOneWorld.cpp`: 씬 구성, 랜덤 맵, 타일 생성, 충돌, BFS.
- `LevelOneCombat.cpp`: 타깃 선택, 전투 판정, 적/보스 AI. 그래프에서 Actor를 조회해 게임 규칙을 적용한다.
- `LevelOneSurvival.cpp`: 채집, 인벤토리, 경험치, 생존, 사망/복원 규칙.
- `LevelOnePresentation.cpp`: 레벨 전용 안내, HUD, 지도, 보스 예고 표시.

공통 객체의 상태와 시각 표현은 Actor에 있고, 여러 객체 사이의 전투/채집 규칙은 레벨 제어 코드에 있다.
레벨별 cpp 분리는 같은 LevelOne 클래스의 책임별 구현 파일이다. 독립적인 범용 전투 시스템까지 분리한 것은 아니다.
기존 `Prototype`은 사용하지 않는 과거 렌더링 데모이며 이번 씬 전환 대상은 현재 실행되는 LevelOne이다.

## 실제 계층

```text
Scene
├─ Terrain
│  └─ TileActor × 44×44
│     └─ BoundaryRock (가장자리 타일만)
├─ Camp (캠프 월드 위치)
│  ├─ RestorationRoom (로컬 위치)
│  └─ Beacon × 2 (로컬 위치)
├─ PlayerActor
│  └─ WeaponActor
├─ Resources → ResourceActor
├─ Enemies → EnemyActor → HealthBarActor
├─ Projectiles → ProjectileActor
├─ Drops → DropActor
├─ Particles → ParticleActor
├─ Stars / GroundMarks / Target
└─ UI → InteractionHints / HUD
```

`PresentationActor`는 레벨별 표시 함수를 연결하는 Actor이다. 별 배경, 바닥 표식, HUD처럼
여러 도형을 하나의 표시 단위로 묶는다. 개별 도형/글자 픽셀마다 Actor를 만들지는 않는다.
UI는 화면 좌표를 사용하는 오버레이이며 월드 위치 투영의 영향을 받지 않는다.

## 사용 예

```cpp
Actor& group = scene.Spawn<Actor>(scene.Root(), "Props", ActorPosition{10, 20});
auto& beacon = scene.Spawn<SpriteActor>(
    group, "Beacon", ActorPosition{2, 0}, LevelArt::Beacon);

// 비콘 월드 위치 = (12, 20). 그룹 이동에 자식이 따라간다.
group.SetLocalPosition({20, 30});
beacon.SetWorldPosition({24, 31});

const ActorId handle = beacon.Id();
scene.Reparent(beacon, scene.Root()); // 기본값: 월드 위치 유지
beacon.Destroy();                  // 순회 도중에도 삭제 요청 가능
scene.FlushDestroyed();            // 프레임 경계에서 메모리 해제
// scene.Find(handle) == nullptr
```

## 수명과 변환 규칙

- 로컬 위치는 부모 기준, 월드 위치는 조상 위치의 합이다. 현재는 2D 평행 이동만 지원한다.
  회전/스케일 변환은 아직 없으며 sprite scale은 개별 도트 그림의 크기다.
- `Reparent`는 기본적으로 월드 위치를 유지한다. false 인자는 로컬 위치를 유지한다.
  자기 자신, 자손으로의 이동, 다른 SceneGraph로의 이동은 거절한다.
- 부모 `active=false`는 자식의 갱신·표시·게임플레이 조회를 막는다.
  `visible=false`는 표시만 막으며 갱신은 계속된다.
- `Destroy`는 해당 하위 트리를 즉시 Find/Query/렌더링 대상에서 제외한다.
  실제 메모리는 Update 종료 또는 FlushDestroyed에서 회수한다.
- Update는 ID 스냅샷을 순회한다. Update 도중 생성된 Actor는 다음 Update부터 갱신된다.
  순회 중 FlushDestroyed는 연기되며 Clear/재귀 순회는 거절된다.
- Clear는 루트 외의 객체를 모두 제거한다. ID는 재사용하지 않아 이전 타깃 핸들이 새 객체를 가리키지 않는다.
- Query는 비소유 reference_wrapper 스냅샷이다. FlushDestroyed/Clear 이후 참조를 저장하지 않는다.
  장기 참조는 ActorId로 저장하고 Find<T>로 재조회한다.
- LevelOne의 그룹/플레이어 포인터는 해당 씬 실행 동안 유지되는 객체다.
  새 맵 생성은 BuildScene에서 Clear 후 모든 포인터를 다시 설정한다.
- 일반 Actor 계층 이동은 시각/객체 위치를 갱신한다. 레벨의 고정 타일 충돌 맵을 동적으로 편집하려면
  해당 blocked/BFS 데이터도 별도로 갱신해야 한다.

## 렌더 순서

Background → Terrain → GroundMarks → GroundItems → World → Effects → WorldOverlay 순으로 그리고,
월드 후처리 후 Overlay를 그린다. 같은 레이어는 월드 x+y 깊이로 안정 정렬한다.
동일 깊이에서는 부모 다음 자식이 그려져 무기가 플레이어에 붙는다.
플레이어 체력·산소·허기·무기 쿨타임·성장 능력치는 PlayerActor에 저장된다.
파티클 이동/만료와 피격 플래시 등 객체 자체 갱신은 Actor::Update로 처리한다.
발사체 충돌과 데미지는 LevelOneCombat의 규칙으로 처리한다.

## 점검

코드 포맷, 소스 선언/정의, 프로젝트 XML과 파일 등록을 점검한다.
빌드/게임 실행/렌더링 결과 확인은 사용자 요청에 따라 수행하지 않는다.
`../Tests/SceneGraphTests.cpp`에 CPU 전용 회귀 테스트를 추가했다. 자동으로 실행하지 않았으며,
게임 프로젝트의 main과 충돌하지 않도록 게임 ClCompile 목록에는 포함하지 않는다.

사용자가 별도 콘솔 테스트 프로젝트에서 다음 세 파일을 추가하면 테스트를 실행할 수 있다.
- Tests/SceneGraphTests.cpp
- SimpleGame/Actor.cpp
- SimpleGame/SceneGraph.cpp

C++14 이상, 미리 컴파일된 헤더 사용 안 함으로 설정한다. GL 라이브러리는 필요 없다.
부모 이동, 월드 위치 설정, reparent, 순환/타 씬 거절, 자식 삭제, ID 무효화,
업데이트 중 생성·삭제, 활성 상속, 깊이 정렬, 월드/HUD 분리, 표시 상속을 검사한다.
