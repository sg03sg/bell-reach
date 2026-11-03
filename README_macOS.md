# SimpleGame — macOS 빌드 가이드

Visual Studio 프로젝트(`SimpleGame.sln`)는 그대로 두고, macOS에서도 동일한 소스를
빌드할 수 있도록 설정을 추가했습니다. Windows 빌드는 영향을 받지 않습니다.

## 필요한 것

Xcode Command Line Tools 뿐입니다. 창과 입력은 GLFW 3.4가 맡는데, Intel · Apple Silicon
공용 정적 라이브러리가 `SimpleGame/Dependencies/GLFW`에 함께 들어 있어 따로 설치할 것이
없습니다. OpenGL과 CoreText는 macOS 시스템 프레임워크를 씁니다.

```bash
xcode-select --install
```

## 빌드 & 실행

```bash
make run
```

| 명령 | 설명 |
| --- | --- |
| `make` | Debug 빌드 (`build/SimpleGame`) |
| `make run` | 빌드 후 실행 |
| `make release` | 최적화 빌드 |
| `make clean` | 빌드 산출물 삭제 |

셰이더는 실행 파일 옆(`build/Shaders`)으로 자동 복사되므로 `build` 디렉터리에서
실행해야 합니다. `make run` 이 이를 처리합니다.

## VS Code

`.vscode/` 설정이 포함되어 있습니다.

- `⌘⇧B` — 빌드
- `F5` — lldb 디버깅 (빌드 후 `build` 디렉터리에서 실행)
- 추천 확장: **C/C++ Extension Pack**, **Shader languages support**

## Windows와 달라진 점

| 항목 | 내용 |
| --- | --- |
| 헤더 include | `"Dependencies\glew.h"` → `"Dependencies/GL_Platform.h"` (역슬래시는 clang에서 인식 불가) |
| GL 로더 | macOS는 `OpenGL.framework`가 코어 함수를 직접 제공 → GLEW 불필요. `GL_Platform.h`가 `glewInit()` / `glewIsSupported()`를 무해한 shim으로 대체 |
| 창 · 입력 | GLFW 3.4 (`Dependencies/GLFW_Platform.h`). macOS는 `lib-macos/libglfw3.a`, Windows는 `lib-vc2022/<Platform>/glfw3.lib`를 정적으로 링크 |
| 컨텍스트 | GLSL `#version 330`을 쓰려면 코어 프로파일이 필요 → macOS에서만 3.3 코어 프로파일 + forward-compat 요청 |
| 레티나 | GLUT 때처럼 960x640 픽셀로 그린다(`GLFW_COCOA_RETINA_FRAMEBUFFER` 끔). 켜면 후처리 비용이 네 배 |
| 키보드 | GLFW가 키를 자리로 알려 주므로 한글 입력 상태에서도 WASD · F가 먹는다 |
| VAO | 코어 프로파일은 VAO 바인딩이 필수 → `Renderer::Initialize()` 시작 시 VAO 생성/바인딩 |
| `stdafx.h` | `targetver.h`, `tchar.h`는 `#if defined(_WIN32)`로 감쌈 |
| 문자열 리터럴 | `ReadFile`/`CompileShaders` 매개변수를 `const char*`로 변경 (C++11 이후 필수) |
| 인코딩 | `Renderer.cpp`의 주석을 CP949 → UTF-8로 변환 |
