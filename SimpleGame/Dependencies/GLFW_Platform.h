#pragma once

//
// GLFW — 창, OpenGL 컨텍스트, 키보드, 마우스.
//
// 헤더와 라이브러리는 Dependencies/GLFW에 함께 들어 있다(README.md).
// 이 파일 기준의 상대 경로로 넣으므로 컴파일러에 include 경로를 따로 줄 필요가 없다.
//
// GL 헤더는 GL_Platform.h가 맡는다(Windows는 GLEW, macOS는 OpenGL 프레임워크).
// GLFW가 제 마음대로 gl.h를 끌어오면 GLEW와 부딪히므로 GLFW_INCLUDE_NONE으로 막는다.
// 그래서 이 파일보다 GL_Platform.h를 먼저 넣어야 한다.
//

#define GLFW_INCLUDE_NONE
#include "GLFW/include/GLFW/glfw3.h"
