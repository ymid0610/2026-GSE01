# Lost Orbit — Blender 모델링 원본

이 폴더가 최신 모델링 산출물이다. **Blender 5.2.2 LTS에서 기본 메시와 BMesh 편집 기능으로 125개 에셋을 새로 제작**했다. 이전 GLB/OBJ 파일을 불러와 저장하는 방식은 사용하지 않았다. 게임 소스 수정, 게임 빌드 및 실행, 런타임 적용은 진행하지 않았다.

## 열 파일

`LostOrbit_Modeling_Master.blend`를 Blender에서 연다. 기본 장면은 `01_NPC_HABITAT`이다. 오른쪽 위 Scene 목록으로 장면을 전환한다.

| 장면 | 내용 |
|---|---|
| 00_ASSET_LIBRARY | 원점에 정렬된 고유 메시 125개. 개별 에셋의 정식 원본 |
| 01_NPC_HABITAT | 머리카락이 보이는 실내 NPC 조합 6명 |
| 02_NPC_EXTERIOR | 밀폐 헬멧·산소 장비를 착용한 실외 조합 6명 |
| 03_NPC_PART_LIBRARY | 몸체·헤어·복장 등 파트 37개 진열 |
| 04_NPC_RESIDENTS_210 | 현재 마을 NPC 210명. 공용 Mesh 데이터 블록을 연결 복제로 재사용 |
| 05_PLANET_VER | 베르다: 청록 거목·뿌리·발광 덩굴·개척 기지 |
| 06_PLANET_NIV | 니바: 빙정·서리 군락·단열 기지·열교환 장치 |
| 07_PLANET_SOL | 솔카: 건조 수목·황토 암반·차양·세라믹 도시 설비 |
| 08_PLANET_MYC | 미코라: 자주색 버섯·균사·포자 군체·격리 전실 |
| 09_PLANET_ORB | 오르비스: 안테나 수목·케이블 군집·금속 잔해·공장 |
| 10_PLANET_NEX | 넥서스 심부: 생체 격자·필라멘트·융합 잔해·고리 구조 |
| 11_SHARED_SETTLEMENT_KIT | 공용 정착지 및 생존 설비 16종 |

장면 안의 카메라·조명·바닥은 검토용이다. 실제 모델은 `LO_` 이름을 가진 에셋과 그 연결 복제다. `00_ASSET_LIBRARY`의 형상은 공통 원점을 유지하기 때문에 겹쳐 보인다. 눈으로 파트를 비교할 때는 `03_NPC_PART_LIBRARY`를 사용한다.

## 모델 구성

고유 에셋 **125개**, 내보내기 기준 **58,570개 삼각형**이다. 원본은 편집하기 좋은 면 구조를 보존했고 단색 재질과 평면 음영을 사용한다. 풀·잎도 두께를 가진 입체 메시다.

| 구분 | 수 |
|---|---:|
| NPC 파트 | 37 |
| 5개 행성 + 최종 지역, 각 12종 | 72 |
| 시장·우체국·관측소·온실·산소·발전·생산 등 공용 에셋 | 16 |

NPC 파트는 남/여 몸체 2, 헤어 6, 얼굴 3, 상의 6, 하의 4, 신발 3, 헬멧 3, 배낭 4, 소품 6종이다. 상의는 생활복·작업복·갑옷·군복·연구복·보온복, 하의는 기본·작업·갑옷·군복 바지다. 성별로 헤어나 의복 조합을 제한하지 않는다.

몸체 파트에는 머리·목·손이 있고, 상의에 양팔 소매가 있다. 의복 내부에서 보이지 않는 몸통을 중복 생성하지 않았다. 기본 신장은 1.8m, 머리는 0.6m로 3등신이며 헤어와 헬멧은 신장 바깥으로 조금 돌출된다. 의복 경계는 허리와 장화 입구에서 겹쳐 연결한다.

## 이름·원점·좌표

- Object 이름과 Mesh 데이터 블록 이름이 동일하다. 예: `LO_NPC_HAIR_003_LongLoose`.
- 원본 에셋의 위치·회전은 0, 배율은 1이며 원점은 지면 기준이다. NPC의 원점은 두 발 사이에 있다.
- Blender 원본은 **+Z 위 / -Y 정면 / m 단위**다.
- `Exports/`의 GLB·OBJ는 **+Y 위 / +Z 정면 / m 단위**로 내보냈다.
- 조합·행성 장면의 진열용 위치는 에셋 원점과 구분한다. 적용용 개별 파일은 모두 원점에 있다.
- Blender Asset Browser에 125개 에셋을 등록했고 `blender_assets.cats.txt`에 파트·행성별 분류를 저장했다.

## NPC별 인덱스 정보

`04_NPC_RESIDENTS_210`에서 `NPC_0001`과 같은 Empty를 선택하고 **Object Properties → Custom Properties**를 확인한다.

각 NPC에는 `part_body`, `part_hair`, `part_face`, `part_upper`, `part_lower`, `part_footwear`, `part_headgear`, `part_backpack`, `part_accessory`가 정수로 들어 있다. `lo_agent_id`, 직업, 초기 마을·주택, 피부·머리·의복 색상 인덱스와 전체 JSON 레코드도 함께 저장했다. 외부 데이터와 대조한 결과는 `Data/blender_validation.json`에 있다.

`Data/npc_appearance_210.json`과 CSV는 같은 210명을 기록한다. 현재 `SettlementSociety.cpp`의 agent ID 1~210, 직업과 초기 주택 대응을 유지했다. 플레이어와 야수는 제외했고 7개 기존 마을은 베르다에 유지했다. 초기 주택 값은 연결용 기준 정보로, 이후 게임의 실제 이주 결과를 덮어쓰는 규칙이 아니다.

인덱스는 슬롯별 0부터 시작하며 `Data/part_library.json`에서 정확한 메시 이름과 GLB/OBJ 경로를 찾는다. 기존 인덱스를 재정렬하지 말고 새로운 항목은 끝에 추가한다. 선택 슬롯의 -1은 없음이다. 현재 NPC 데이터는 공용 파트와 색상 조합으로 개체를 구분한다.

각 주민의 파트 Object는 원본 Mesh 데이터 블록을 공유한다. 피부·머리색·의복색은 Object 단위 Material 슬롯으로 다르게 지정했다. NPC 210명용 완성형 Mesh를 각각 복제하지 않았다. 마을 주민이 사용하지 않는 필터·차폐 헬멧 같은 파트는 행성 장면과 에셋 라이브러리에 보존된다.

실외에서는 머리카락을 수납하고 헬멧·산소 장비를 표시한다. 안전한 실내에서는 헬멧·배낭을 숨기고 헤어를 표시한다. 인덱스 자체는 유지하고 Object의 표시 상태만 달리했다. `part_*` 속성은 적용용 데이터이며 속성 숫자를 바꾸면 즉시 메시가 교체되는 UI나 게임 코드는 포함하지 않았다.

## 다른 작업에 전달하기

1. 편집 원본: `LostOrbit_Modeling_Master.blend`.
2. 개별 교환 파일: `Exports/NPC/`, `Exports/Environment/`, `Exports/Shared/`의 GLB·OBJ/MTL.
3. 메시 목록: `Data/mesh_catalog.json`.
4. 인덱스 해석: `Data/part_library.json`.
5. 210명 외형: `Data/npc_appearance_210.json`, CSV.
6. 팔레트: `Data/materials_and_palettes.json`.
7. 실제 Blender 렌더: `Renders/`.

JSON은 Blender 내부의 `DATA__` Text 블록에도 저장했다. Text Editor에서 열어 볼 수 있으며 실행 스크립트가 아니다. GLB와 OBJ는 Blender 자체 내보내기 기능으로 생성했다. GLB는 재질과 투명도를 포함한다. OBJ는 표준 MTL 재질을 사용하며 이전 프로토타입의 정점 RGB 전용 로더에 연결하려면 후속 적용 작업에서 재질 처리가 필요하다.

현재 산출물은 **정적 모델**이다. 리그·본·스킨 웨이트·애니메이션·게임 충돌체·런타임 조합·Agent 필드·세이브 연결·건물 실내는 포함하지 않는다. 모델링 외 작업은 진행하지 않았다.
