# Blender 모델

원본 `.blend`, OBJ/MTL 내보내기, 카탈로그와 `BlenderRuntime` 바이너리를 유지합니다.
새 세계관이 정해질 때까지 기존 모델을 임시 표현 에셋으로 사용합니다.
에셋 안의 지역명과 모델 ID는 기존 바이너리 호환용 명칭입니다.

`BlenderModels`는 게임 시뮬레이션과 독립된 모델 로더·렌더러입니다.
위치는 `WorldPosition`으로 받고, GPU에는 카메라 상대 위치를 전달합니다.
`Begin` → `Add` / `AddResident` → `Draw` 순서로 사용합니다.
모델은 깊이 테스트와 인스턴싱으로 렌더링하며 발광 정보는 후처리로 전달합니다.

```powershell
node Tools/PrepareBlenderModels.mjs --check
node Tools/PrepareBlenderModels.mjs
```

Blender에서 OBJ/MTL을 다시 내보낸 후 데이터를 준비하고 프로젝트를 빌드합니다.
빌드가 `models.bin`과 `manifest.json`을 실행 파일 옆으로 복사합니다.
현재 바이너리 v2는 고정 카탈로그와 캐릭터 파츠·외형 테이블을 포함합니다.
모델 추가 시 준비 스크립트와 `BlenderModels` 열거형·버전을 함께 변경해야 합니다.
