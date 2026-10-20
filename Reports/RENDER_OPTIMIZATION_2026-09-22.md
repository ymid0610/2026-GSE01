# 렌더링 최적화 분석 리포트 — 2026-09-22

## 1. 관측값과 결론의 범위

기준 커밋: `3e918df` (Actor/SceneGraph + 최초 렌더 프로파일러).
사용자가 제공한 측정: FPS 45.1 / 47.8 / 46.4, 평균 프레임 간격 22.2 / 20.9 / 21.5 ms,
draw call은 모든 표본에서 12회.

**12회 자체만으로 병목이라고 판단할 수 없다.** 기존 Renderer는 이미 모든 도형을
월드 1배치/HUD 1배치로 합친다. 12회 중 10회는 화면 전체/축소 화면 후처리다.
따라서 객체 종류별로 별도 instanced draw를 만들면 오히려 호출 수가 늘어날 수 있다.
문제는 draw 개수와 별도로 도트 픽셀·원·그림자의 정점 생성 및 업로드를 반복한다는 점이다.

이번 변경은 (A) 캐시/인스턴싱으로 지오메트리 생성과 전송을 줄이고,
(B) 후처리 패스 수를 줄이며, (C) CPU/GPU/캐시/설정별 로그로 효과를 확인하는 구조다.
**아래 개선량은 소스 분석에 따른 수치다. 변경 후 게임 FPS/GPU 시간은 아직 측정하지 않았다.**
사용자 방침에 따라 게임 빌드·실행·시각 결과 확인은 수행하지 않았다.

## 2. 12회 draw call의 구성과 변경

아래는 HDR 사용 가능, 월드/HUD 모두 존재, Bloom/edge blur 활성, 배치 용량 초과 없음 기준이다.

| 패스 | 이전/Reference | Compact 기본값 | 변경 |
|---|---:|---:|---|
| 월드 | 1 | 1 | 동적 정점 배치 → 캐시 메시 인스턴스 배치 |
| Bloom 추출 | 1 | 1 | 작은 발광체 footprint 추출 유지 |
| 좁은 Bloom H/V blur | 4 | 2 | H/V 두 쌍 → 한 쌍 |
| 넓은 Bloom H/V blur | 2 | 2 | 넓은 halo 유지 |
| 주변부 scene blur | 2 | 0 | 최종 합성에 3×3 필터 통합 |
| HDR/tone map/비넷/합성 | 1 | 1 | 주변부 필터 포함 |
| HUD | 1 | 1 | 글자와 UI 도형도 공통 인스턴스 배치 |
| 합계 | **12** | **8** | **4회, 약 33.3% 감소 예상** |

`F7`: Compact ↔ Reference. `F6`: 기본값(Compact) 복귀.
Reference는 기존 후처리 설정이며 **기존 CPU 메시 생성 Renderer로 되돌리는 기능은 아니다.**
F2로 후처리를 비활성화해도 HDR 결과 표시를 위한 합성 1회가 필요해 보통 총 3회다.
HDR 타깃을 사용할 수 없는 직접 렌더 경로는 보통 월드/HUD 2회다.

품질/성능의 교환:
- Bloom 반복 감소로 좁은 glow의 폭이 달라질 수 있다.
- Compact 주변부 필터는 기존 반해상도 2-pass Gaussian과 수학적으로 같지 않다.
- 합성 셰이더의 샘플 수는 늘어난다. 패스 수가 줄어도 GPU가 빨라진다고 보장할 수 없다.
- F7 비교 모드의 동일 장면 로그와 시각 확인으로 최종 기본값을 판단한다.
- 이전 패스의 텍스처를 읽는 후처리는 의존성이 있어 모두 하나의 일반 draw로 합칠 수 없다.

## 3. 배치/인스턴싱 구조

`Renderer::CacheMesh(key, builder)`로 불변 메시를 등록하고
`Renderer::DrawMesh(handle, position, scaleX, scaleY, tint, flash)`로 인스턴스를 제출한다.

```text
메시 파일 / 최초 builder
    → CPU 불변 MeshCache
    → GPU RGBA32F texture-buffer 메시 아틀라스 (변경 시에만 업로드)

매 프레임 Actor 제출
    → 오브젝트 변환/색/UV/피격 상태 (64 bytes/object)
    → 순서대로 나열한 삼각형 참조 (8 bytes/triangle)
    → glDrawArraysInstanced(GL_TRIANGLES, 0, 3, triangleCount)
```

이것은 **메시를 삼각형 인스턴스로 펼치는 ordered mesh batching**이다.
각 삼각형은 정적 아틀라스의 정점 위치와 오브젝트 레코드를 참조한다.
메시별 draw 대신 서로 다른 메시를 같은 호출에 섞을 수 있으며 OpenGL 3.3 경로를 사용한다.
동일 메시도 같은 정적 정점 범위를 재사용하므로 매 프레임 정점을 변환·복제하지 않는다.

SceneGraph의 제출 순서를 유지한다. 텍스처/메시 종류별로 정렬하지 않아 반투명, 그림자,
앞뒤 가림, emission 마스킹, HUD 문자 혼합의 painter order를 유지한다.
월드와 HUD는 후처리 경계 때문에 별도 배치다. 드라이버의 instance TBO 용량을 넘으면
순서를 유지해 Flush하고 `batch_split` 이벤트를 남긴다. 이때 호출 수는 예상값보다 늘 수 있다.

일반 Rect/Line/Text도 정적 unit quad를 재사용한다. 삼각형은 unit triangle,
타원은 단위원 메시 + 인스턴스 scale을 사용한다. Ring과 픽셀 그림자는 크기별 캐시다.
움직임·좌우 반전·피격 flash·색상·카메라 변환은 파일을 새로 만들지 않고 인스턴스 값만 바꾼다.

## 4. 도트 메시와 전송량 — 소스 계산

같은 행에서 같은 색이 이어지는 픽셀을 한 사각형으로 병합한다.
원본 색상/투명 영역을 유지한다. 이전 정점은 36 bytes이며 사각형마다 6정점을 보냈다.
새 인스턴스 전송량은 스프라이트당 `64 + 8 × 삼각형 수`다.
아래는 스프라이트 자체만의 값이며 그림자·무기·체력바·정적 최초 업로드는 제외한다.

| 스프라이트 | 이전 정점 | 캐시 정점 | 이전 매프레임 bytes | 새 매프레임 bytes |
|---|---:|---:|---:|---:|
| 우주복 | 1,146 | 600 | 41,256 | 1,664 |
| 드론 | 774 | 372 | 27,864 | 1,056 |
| 수호기 | 1,536 | 726 | 55,296 | 2,000 |
| 광물 | 498 | 264 | 17,928 | 768 |
| 잔해 | 558 | 246 | 20,088 | 720 |
| 식물 | 522 | 258 | 18,792 | 752 |
| 암석 | 480 | 156 | 17,280 | 480 |
| 복원실 | 1,494 | 588 | 53,784 | 1,632 |
| 비콘 | 162 | 114 | 5,832 | 368 |
| 드랍 | 240 | 108 | 8,640 | 352 |

일반 사각형/글자 하나는 216 → 80 bytes의 동적 전송으로 바뀐다.
새 정적 메시 정점은 GPU 조회 정렬을 위해 48 bytes다. 초기 캐시/GPU 상주 메모리는 추가로 든다.
정점 셰이더의 texture-buffer 조회 비용도 추가된다. 전송량 감소율을 FPS 증가율로 해석하면 안 된다.

## 5. 파일 캐시와 유효성

저장 위치: **실행 파일 옆 `MeshCache/*.mesh`**. 처음 필요한 메시를 생성하고 파일로 저장하며,
다음 실행에서는 파일을 읽어 GPU 아틀라스에 한 번 등록한다. 이후 같은 실행에서는 메모리 캐시를 쓴다.
캐시 파일은 실행 시 생성하므로 이번 소스 변경에 실제 실행 결과 캐시를 첨부하지 않았다.

- 키: 도트 원본 행/팔레트 해시, 도형 파라미터, 생성 알고리즘 버전.
- 헤더: magic, 포맷 버전, 정점 stride, key 길이, 정점 수, payload FNV-1a checksum.
- 전체 키 비교, 실제 파일 크기, triangle 배수, float 유효값, 색 범위, 정점 수 제한 검증.
- 손상/구버전이면 `cache_reject` 기록 후 builder로 재생성.
- 임시 파일에 기록한 뒤 교체한다. 파일 쓰기 불가 시 메모리 캐시로 계속 동작하며 오류를 기록한다.
- Windows x86/x64 little-endian float 포맷. 타 플랫폼 캐시 포맷으로 일반화한 것은 아니다.
- GPU 메시 아틀라스가 드라이버 한도를 초과하면 `cache_error`를 기록하고 해당 메시 등록을 거절한다.
  현재 레벨용 경로이며 무한 자산에 대한 eviction/페이지 관리/청크 스트리밍은 후속 작업이다.
- 캐시 파일/런타임 프로파일 파일은 `.gitignore`에 제외했다.
- GDI 폰트 아틀라스는 기존처럼 실행 중 캐시한다. 폰트 bitmap 파일 캐시까지 도입하지는 않았다.

warm 상태에서는 `cache_builds=0`, `cache_loads=0`, `static_upload_bytes=0`을 기대한다.
새로운 스프라이트나 도형이 처음 보이면 캐시 로딩/생성과 아틀라스 재업로드가 발생할 수 있다.
카메라 이동 자체는 기존 메시를 새로 만들지 않는다.

## 6. 지속적인 분석 로그

실행 파일 옆 `Profiling/render_날짜_시간_PID_*`에 실행마다 별도 파일을 만든다.

| 파일 | 기록 |
|---|---|
| `_frames.csv` | 매 프레임 CPU 시간, 간격, 패스별 draw, 동적/정적 bytes, 인스턴스 수, 캐시 정보, 후처리 설정, 해상도 |
| `_gpu.csv` | GPU query가 완료된 프레임 ID와 `gpu_render_ms` |
| `_events.log` | GPU/드라이버/Debug·Release 정보, 시드, viewport, 설정 변경, cache build/load/reject/error, batch split |

CSV는 버퍼링하고 약 1초마다 flush한다. 종료 시 닫는다. 콘솔 요약도 1초마다 출력한다.
원본 CSV는 상세 분석용이며 콘솔의 last/avg 값과 혼동하지 않는다.

주요 시간 정의:
- `frame_interval_ms`: 연속된 완료 프레임의 실제 시간 차이. 첫 프레임/표시 전환 후는 -1.
- `cpu_render_ms`: BeginFrame부터 EndRender까지. draw 제출, 메시 준비, 캐시 I/O 및 드라이버 대기 포함.
- `swap_ms`: EndRender부터 buffer swap 완료까지. VSync/드라이버 대기에 영향을 받는다.
- `update_ms`: 해당 프레임 전에 실행한 fixed update들의 누적 CPU 시간.
- `scene_update_ms`: Update의 하위 범위. `scene_render_ms`, `post_cpu_ms`도 render의 하위 범위.
  **중첩된 CPU 범위를 전부 더하면 안 된다.**
- `gpu_render_ms`: world/HUD/post command 구간의 비동기 GL_TIME_ELAPSED 결과. swap 제외.
  CPU가 늦게 명령을 공급하면 구간 내 idle gap의 영향도 있을 수 있다.
  세부 GPU 병목은 향후 GPU capture/패스별 query로 확인한다.
- GPU query는 8개 ring을 사용하고 결과 준비 여부만 확인한다. 결과가 없으면 기다리지 않고
  해당 샘플을 건너뛰며 로그에 남긴다. `glFinish`를 추가하지 않는다.
- GPU 결과가 늦게 나오므로 반드시 frame ID로 join한다. CSV 행 순서로 합치지 않는다.
- `dynamic_upload_bytes`: 인스턴스와 삼각형 참조 버퍼의 전송 바이트.
- `static_upload_bytes`: 정적 메시 아틀라스 업로드. 텍스처/폰트/FBO 메모리 사용량 전체는 아니다.
- `mesh_objects`: renderer 제출 레코드 수이며 Actor 수와 다르다.
- `triangle_instances`: 실제 triangle instancing 수.

## 7. 비교 절차와 자동 리포트

1. 동일 빌드 구성, 창 크기, GPU 전원 상태에서 실행한다. Debug와 Release는 별도 취급한다.
2. 첫 실행에서는 캐시가 없는 상태를 기록한다. 게임 정상 종료 후 다시 실행해 warm cache를 기록한다.
3. 동일 실행/시드/위치에서 Compact 20~30초, F7 Reference 20~30초를 기록한다.
4. F2/F4/F5도 사용하면 후처리 전체/edge/Bloom의 영향이 분리된다.
5. 스프라이트 생성·드랍·투사체가 많은 전투와 평상시 탐색은 별도 구간으로 기록한다.
6. 다음 명령으로 CSV를 분석한다. 경로는 실제 파일로 바꾼다.

```powershell
python Tools/AnalyzeRenderLog.py "x64/Debug/Profiling/render_실제세션_frames.csv" --skip-seconds 5
```

기본 출력은 같은 디렉터리의 `*_frames.analysis.md`다. `--output`으로 경로를 지정할 수 있다.
GPU CSV와 events.log는 같은 prefix로 자동 연결한다. 설정/시드/표시 리셋별 연속 구간으로 나누고,
각 구간의 처음 5초를 제외한 평균·중앙값·P95·최댓값과 GPU 샘플 커버리지를 표시한다.
짧은 구간은 측정값을 꾸며내지 않고 표본 부족으로 표시한다.

측정 시 유지되는 기존 스케줄링: GLUT timer 16 ms, fixed update 60 Hz.
타이머 대기와 update/render 소요가 합쳐져 실제 표시 FPS가 60보다 낮을 수 있다.
이번 작업에서 무제한 프레임 루프로 바꾸지 않았으므로 raw FPS를 하드웨어 최대 성능으로 읽지 않는다.
로그 기록 자체의 비용도 wall-clock FPS에 포함된다.

## 8. 후속 개선 판단 기준

| 관측 | 다음 분석/개선 |
|---|---|
| CPU 높고 GPU 낮음, scene_render 높음 | SceneGraph culling, typed query/변환 캐시, 정적 청크 명령 캐시 |
| warm 상태 cache_builds/static uploads 지속 | 키 안정성, 동적 파라미터 폭증, 프리워밍/캐시 정책 |
| 업로드 크고 CPU 제출 높음 | object command 재사용, persistent/ring buffer, triangle-reference GPU 상주 |
| GPU 높고 Compact 불리함 | 합성 샘플 비용, 반해상도 blur 유지, bloom 해상도/품질 조절 |
| swap_ms 높음 | VSync/드라이버 queue/presentation 설정 확인 |
| batch_split 발생 | instance TBO 한도, 배치 크기, 여러 아틀라스 페이지 전략 |
| 프레임 P95만 높음 | cold asset 등장, 폰트 glyph 생성, 파일 I/O, 로그 flush 상관 분석 |

공통 shader/텍스처 아틀라스 공유, draw 상태 변경 축소, 시야 밖 객체 제외는 batching의 기본이다.
다만 반투명 객체를 무작정 재정렬하거나 후처리 의존성을 무시해 호출을 합치면 결과가 달라진다.
후속 변경은 `PERFORMANCE_CHANGELOG.md`에 가설·변경·로그 파일·결과·판정을 누적한다.

## 9. 이번 검증 범위

- 소스 레이아웃/프로젝트 등록/기존 draw 호출 계측 경로/코드 포맷 점검.
- 합성 CSV를 이용한 분석 도구 회귀 테스트 3개 통과.
- 도트 원본에서 행 병합 후 정점 수·전송량을 정적으로 계산.
- 게임 및 C++/GLSL 빌드, 런타임 캐시 생성, GPU 동작과 화질 비교는 미실행.
- 따라서 8회는 코드 경로상 예상값이며 FPS 개선·무오류 실행을 검증했다고 주장하지 않는다.
