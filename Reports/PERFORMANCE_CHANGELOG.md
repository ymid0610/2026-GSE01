# 성능 변경 이력

이 문서는 기존 항목을 지우지 않고 날짜별 분석과 측정 결과를 추가한다.
실행 로그 원본은 실행 파일 옆 Profiling에 보관한다. 리포트에는 실측/추정/미검증을 구분한다.

## 2026-09-22 / RENDER-001 / 기준 분석

- 입력: 사용자 콘솔 로그 FPS 45.1, 47.8, 46.4 / frame ms 22.2, 20.9, 21.5 / draw 12.
- 기준 코드: 3e918df.
- 확인: 월드/HUD는 이미 2배치. 후처리 10회. 도트/곡면 정점 생성과 정점 업로드는 매 프레임 반복.
- 가설: CPU 지오메트리 생성/전송, 후처리 GPU 비용, 타이머/Swap 대기 모두 후보.
- 판정: draw 12만으로 GPU/CPU 병목을 확정하지 않음.

## 2026-09-22 / RENDER-002 / 불변 메시 캐시와 ordered instancing

- 변경: 버전/키/체크섬으로 검증하는 .mesh 파일 캐시, GPU 정적 메시 아틀라스.
- 변경: 서로 다른 메시를 순서 보존 triangle instances로 합쳐 월드/HUD 각 1회 제출.
- 변경: 도트의 같은 색 가로 구간 병합. 원·Ring·그림자·글자 quad 캐시.
- 정적 계산: 우주복 1,146→600 vertices, 동적 업로드 41,256→1,664 bytes/개.
- 검증: 소스 계산. 실제 FPS/GPU 시간은 미측정.
- 한계: triangle 참조/인스턴스 스트림은 프레임마다 제출. 완전 무할당 또는 제로 업로드는 아님.

## 2026-09-22 / RENDER-003 / 후처리 Compact 및 비교 모드

- 변경: 좁은 Bloom H/V 2쌍→1쌍, edge blur를 최종 합성의 3×3 필터로 통합.
- 예상: 기본 draw 12→8 (33.3% 감소). F7로 Reference 12회 경로와 비교 가능.
- 한계: blur 커널/범위와 샘플 비용이 다름. 화질과 GPU 시간 확인 필요.
- 실측 결과: 미측정. 사용자가 빌드/실행 후 로그를 확보해야 함.

## 2026-09-22 / RENDER-004 / 지속 측정 체계

- 추가: 실행별 frames.csv, gpu.csv, events.log.
- 추가: 패스별 draw, CPU 범위, 비동기 GPU query, 캐시/업로드/인스턴스 수, 설정/viewport/seed 정보.
- 추가: Tools/AnalyzeRenderLog.py가 연속 설정/시드 구간별 P95/평균 리포트 생성.
- 검증: 합성 CSV 테스트 3개 통과(모드 분리/GPU frame join/짧은 warmup 구간/잘못된 schema/표시 리셋).
- 미실행: 게임 빌드/실행/GPU 시각 검증. 로그 분석 테스트는 게임 실행과 별개.

## 다음 실측 기록 양식

- 날짜 / 변경 ID / 커밋:
- 가설과 변경 내용:
- 빌드 Debug/Release, GPU, 드라이버, 창 크기, 시드, 장면/동선:
- Cold/Warm 캐시 여부 및 Compact/Reference:
- 원본 frames.csv / gpu.csv / events.log / analysis.md 경로:
- 비교 구간과 제외한 warmup:
- 평균 FPS, frame P95, CPU render P95, GPU P95, swap P95:
- world/HUD/post draw, 업로드량, cache misses, batch split:
- 화질/겹침/글자/좌우 반전/피격/Bloom 확인:
- 결과와 채택/회귀/추가 조사 판정:
