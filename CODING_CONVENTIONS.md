# 코드 작성 규칙

직접 작성한 C++ 코드와 GLSL 셰이더에 줄바꿈을 넉넉히 사용하는 스타일을 적용합니다.
포맷의 기준은 저장소 루트의 `.clang-format`입니다.

- 공백 4칸으로 들여쓰며 탭은 사용하지 않습니다.
- 함수, 클래스, 조건문, 반복문의 여는 중괄호는 다음 줄에 둡니다.
- 짧은 조건문과 반복문에도 중괄호를 사용합니다.
- 여러 실행문을 한 줄에 나열하지 않습니다.
- 함수 정의 사이에는 빈 줄을 둡니다.
- 긴 인자 목록과 생성자 초기화 목록은 여러 줄로 나눕니다.
- 권장 줄 길이는 100자입니다. 긴 문자열은 포맷터가 안전하게 처리하는 범위에서 유지합니다.
- include 순서는 유지합니다. 미리 컴파일된 헤더 `stdafx.h`를 이동하지 않습니다.
- 기존 변수명, 수식, 상수와 게임 동작은 스타일 정리 과정에서 변경하지 않습니다.
- 외부 라이브러리인 `SimpleGame/Dependencies`와 빌드 출력 폴더는 포맷하지 않습니다.
- C++ 파일은 기존 한국어 지원을 위해 UTF-8 BOM, GLSL은 UTF-8 BOM 없음으로 유지합니다.

```cpp
void UpdatePlayer(float deltaTime)
{
    if (isAlive)
    {
        Move(deltaTime);
        UpdateOxygen(deltaTime);
    }
}
```

## 포맷 적용

프로젝트 루트의 PowerShell에서 실행합니다. clang-format 19 이상을 사용합니다.

```powershell
.\Format-Code.ps1
```

경로를 직접 지정할 수도 있습니다.

```powershell
.\Format-Code.ps1 -Formatter 'C:\path\to\clang-format.exe'
```

파일 변경 없이 스타일만 확인하려면 다음 명령을 사용합니다.

```powershell
.\Format-Code.ps1 -Check
```

이 스크립트는 소스와 셰이더의 포맷만 처리합니다. 빌드나 게임 실행은 하지 않습니다.
특별한 요청이 없으면 빌드와 실행 결과 확인은 사용자가 담당합니다.
