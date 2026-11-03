# GLFW 3.4

창 · OpenGL 컨텍스트 · 키보드 · 마우스를 맡는 라이브러리. 예전의 GLUT(macOS) ·
freeglut(Windows)를 대신한다.

공식 배포본(https://github.com/glfw/glfw/releases/tag/3.4)에서 이 프로젝트가 쓰는
것만 골라 담았다. 저장소에 함께 들어 있으므로 따로 설치할 것이 없다.

| 경로 | 쓰는 곳 | 원본 |
| --- | --- | --- |
| `include/GLFW/` | 모든 환경 | `glfw-3.4.bin.*/include/GLFW` |
| `lib-macos/libglfw3.a` | macOS (Makefile) — Intel · Apple Silicon 공용(universal), macOS 11 이상 | `glfw-3.4.bin.MACOS/lib-universal` |
| `lib-vc2022/x64/glfw3.lib` | Windows 64비트 (Visual Studio 2022, v143) | `glfw-3.4.bin.WIN64/lib-vc2022` |
| `lib-vc2022/Win32/glfw3.lib` | Windows 32비트 (Visual Studio 2022, v143) | `glfw-3.4.bin.WIN32/lib-vc2022` |

모두 정적 라이브러리라 실행 파일 옆에 DLL을 둘 필요가 없다.
Windows의 `glfw3.lib`는 멀티스레드 DLL 런타임(/MD)용이고, 디버그 런타임(/MDd)과도
함께 링크된다.

코드에서는 `Dependencies/GLFW_Platform.h`를 거쳐 쓴다(`GLFW_INCLUDE_NONE`으로
GL 헤더는 `GL_Platform.h`가 맡는다).

받은 압축 파일의 SHA-256

```
6775085bdae60312a3002bff2e39779a83bc72a7e1c810bd806fddb00cb35fd0  glfw-3.4.bin.MACOS.zip
54efa829400f2a0537f742b2b3bdd74e437bb4f2f048e4b7d3c5557d11a611e6  glfw-3.4.bin.WIN64.zip
59af286ed9e1422d512e2b26ccb0c3100c600277279d305e3df6d64a74728f8a  glfw-3.4.bin.WIN32.zip
```

라이선스는 zlib/libpng(`LICENSE.md`).
