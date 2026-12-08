/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)

This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/

#include "stdafx.h"
#include <iostream>
#include <string>
#include <fstream>
#include <vector>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include "Dependencies/GL_Platform.h"     // GL 헤더가 먼저다(GLFW_Platform.h 참고)
#include "Dependencies/GLFW_Platform.h"

#include "Renderer.h"
#include "Game.h"
#include "Input.h"
#include "PostProcess.h"
#include "Monitor.h"
#include "Profiler.h"
// 맵이 30 x 20 타일, 타일 한 칸이 32픽셀이므로 창 크기가 결정된다.
const int WINDOW_WIDTH = 960;
const int WINDOW_HEIGHT = 640;

Renderer* g_Renderer = NULL;
Game g_Game;
Input g_Input;
PostProcess g_Post;

GLFWwindow* g_Window = NULL;
double g_PreviousTime = 0.0;

// ── 개발용 자동 캡처 ─────────────────────────────────────────────
// `SimpleGame --shot <경로>` 로 실행하면 정해진 경로를 걸어다닌 뒤
// 프레임버퍼를 PPM으로 저장하고 종료한다. 화면 기록 권한 없이도
// 렌더링 결과를 확인할 수 있어, 혼자 개발할 때 눈 역할을 한다.
bool g_ShotMode = false;
const char* g_ShotPath = NULL;
float g_ShotElapsed = 0.0f;
bool g_ShotHouse = false;   // --shot-house: 걷지 않고 집 안에 들어가 찍는다
bool g_ShotNight = false;   // --shot-night: 밤으로 돌리고 집 사람을 재운다
bool g_Shot2D = false;      // --shot-2d: 3D 모델을 끄고 찍는다
int g_ShotSearch = 0;       // --shot-search: 둘째 마을의 단서가 있는 집 · --shot-sleeper: 굳은 사람이 있는 집
bool g_ShotStaged = false;

void SaveFramebuffer(const char* path)
{
	GLint viewport[4] = { 0, 0, 0, 0 };
	glGetIntegerv(GL_VIEWPORT, viewport);
	const int width = viewport[2];
	const int height = viewport[3];

	std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * 3);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());

	std::ofstream file(path, std::ios::binary);
	if (!file)
	{
		std::cout << "캡처 실패: " << path << "\n";
		return;
	}

	file << "P6\n" << width << " " << height << "\n255\n";

	// OpenGL은 아래에서 위로 읽으므로 뒤집어서 쓴다.
	for (int y = height - 1; y >= 0; --y)
	{
		file.write(reinterpret_cast<const char*>(&pixels[static_cast<size_t>(y) * width * 3]),
		           static_cast<std::streamsize>(width) * 3);
	}

	std::cout << "캡처 저장: " << path << " (" << width << "x" << height << ")\n";
}

// 캡처용으로 미리 정해둔 이동 경로. 발자국이 남는 것을 보이기 위한 것이다.
void DriveScriptedWalk(float elapsed)
{
	const unsigned char keys[4] = { 'd', 's', 'a', 'w' };
	const float until[4] = { 1.0f, 1.8f, 3.2f, 4.2f };

	for (int i = 0; i < 4; ++i)
	{
		g_Input.OnKeyUp(keys[i]);
	}

	for (int i = 0; i < 4; ++i)
	{
		if (elapsed < until[i])
		{
			g_Input.OnKeyDown(keys[i]);
			return;
		}
	}
}

// ── 콘솔 진단 ──
// 프레임에 걸린 시간과 그린 횟수를 모아 1초마다 한 줄로 찍는다.
Profiler g_Profiler;

// 성능 기록을 남길 폴더. --perf 로 바꾼다. 기본값으로도 남겨 두는 것은,
// 나중에 "그때 왜 느렸지"를 돌아보려면 평소에 쌓여 있어야 하기 때문이다.
std::string g_PerfLogPath = "perf";
bool g_StartBatching = true;

// 모니터링 — 브라우저로 들여다보는 창. --port 0 이면 띄우지 않는다.
Monitor g_Monitor;
int g_MonitorPort = 8787;
float g_MonitorTimer = 0.0f;
Profiler::Frame g_FrameStats;

void RenderScene(void)
{
	// 배경이 곧 연기다. Game의 안개 층이 이 위에 땅을 아주 어둡게 깐다.
	// 후처리의 비네트도 이 색으로 가라앉는다.
	g_Renderer->ResetDrawCount();
	g_Post.ResetDrawCount();

	g_Post.BeginScene(0.020f, 0.022f, 0.031f);

	g_Renderer->ResetSample();
	g_Game.Render(g_Renderer);

	// 쌓아 둔 것을 내보내야 장면이 완성된다. 후처리로 넘기기 전에 반드시.
	g_Renderer->Flush();
	g_FrameStats.sceneDrawCalls = g_Renderer->DrawCount();

	// 장면(HDR) -> 번짐 · 가장자리 흐림 · 톤 매핑 · 비네트 -> 화면
	g_Post.EndScene();
	g_FrameStats.postDrawCalls = g_Post.DrawCount();

	// HUD는 후처리가 끝난 화면 위에. 비네트에 가려지지 않는다.
	g_Game.RenderHud(g_Renderer);
	g_Renderer->Flush();
	g_FrameStats.hudDrawCalls = g_Renderer->DrawCount() - g_FrameStats.sceneDrawCalls;
	g_FrameStats.sample = g_Renderer->Sample();

	// 이 프레임에 걸린 시간은 Idle이 재어 둔 값이다. 그리기가 끝난 지금 함께 기록한다.
	g_Profiler.AddFrame(g_FrameStats);
	if (g_Profiler.ShouldReport())
	{
		Profiler::State state;
		state.level = g_Game.Level();
		state.health = static_cast<int>(g_Game.Health());
		state.enemies = static_cast<int>(g_Game.EnemyCount());
		state.actors = static_cast<int>(g_Game.ActorCount());
		state.lightChunks = static_cast<int>(g_Game.LitChunks());
		state.mapChunks = static_cast<int>(g_Game.MapChunks());
		state.oilPercent = static_cast<int>(g_Game.Oil() * 100.0f);
		state.rungRegions = g_Game.RungRegions();
		state.playerX = g_Game.PlayerX();
		state.playerY = g_Game.PlayerY();
		state.batching = g_Renderer->IsBatching();

		// 모니터가 보고 있으면 이 순간의 상태를 놓아 둔다.
		// 요약을 내는 박자에 얹어 두면 따로 재지 않아도 된다.
		if (g_Monitor.IsRunning())
		{
			g_Monitor.Publish(g_Game.BuildStatusJson(
				static_cast<float>(g_FrameStats.seconds > 0.0001f ? 1.0f / g_FrameStats.seconds : 0.0f)));
		}

		std::cout << g_Profiler.Report(state) << "\n"
		          << "[상태] Lv " << g_Game.Level()
		          << "  체력 " << static_cast<int>(g_Game.Health())
		          << "  적 " << g_Game.EnemyCount()
		          << "  액터 " << g_Game.ActorCount()
		          << "  |  빛청크 " << g_Game.LitChunks()
		          << "  맵청크 " << g_Game.MapChunks()
		          << "  |  기름 " << static_cast<int>(g_Game.Oil() * 100.0f) << "%"
		          << "  울린 종 " << g_Game.RungRegions()
		          << "  동행 " << (g_Game.HasCompanion()
		                 ? (g_Game.CompanionDarkness() >= 1.0f ? "굳음"
		                    : (g_Game.CompanionDarkness() > 0.5f ? "위험" : "함께"))
		                 : "없음")
		          << "  |  위치 " << static_cast<int>(g_Game.PlayerX())
		          << ", " << static_cast<int>(g_Game.PlayerY())
		          << std::endl;
	}

	if (g_ShotMode && g_ShotElapsed > 4.5f)
	{
		SaveFramebuffer(g_ShotPath);
		glfwSetWindowShouldClose(g_Window, GLFW_TRUE);
		return;
	}

	glfwSwapBuffers(g_Window);
}

void Idle(void)
{
	// GLUT 시절에는 밀리초 정수였다. GLFW의 시계는 마이크로초보다 촘촘하다.
	const double now = glfwGetTime();
	const float measuredSeconds = static_cast<float>(now - g_PreviousTime);
	g_PreviousTime = now;

	// 프로파일러에는 자르기 전의 값을 준다. 잘라서 넘기면 진짜 튄 프레임이 감춰진다.
	g_FrameStats.seconds = measuredSeconds;

	// 창을 옮기거나 디버거에 멈춰 있다가 돌아오면 큰 값이 튄다.
	// 그대로 두면 플레이어가 벽을 뚫고 순간이동하므로, 게임에는 자른 값을 준다.
	float deltaSeconds = measuredSeconds;
	if (deltaSeconds > 0.1f)
	{
		deltaSeconds = 0.1f;
	}

	if (g_ShotMode)
	{
		g_ShotElapsed += deltaSeconds;
		if (g_ShotHouse || g_ShotSearch != 0)
		{
			// 모델은 첫 그림에서 준비된다. 조금 기다렸다가 한 번만 자리를 잡는다
			if (!g_ShotStaged && g_ShotElapsed > 0.3f)
			{
				g_ShotStaged = true;
				if (g_ShotSearch != 0)
				{
					g_Game.DebugSearchHouse(g_ShotSearch == 2);
				}
				else
				{
					g_Game.DebugEnterHouse(g_ShotNight);
				}
				if (g_Shot2D && g_Game.IsModelsOn())
				{
					g_Game.ToggleModels();
				}
			}
		}
		else
		{
			DriveScriptedWalk(g_ShotElapsed);
		}
	}

	g_Game.Update(deltaSeconds, g_Input);
}

// 창 좌표(왼쪽 위가 원점, y 아래) → HUD 좌표(가운데가 원점, y 위).
// 창을 늘려도 게임은 960x640 논리 화면으로 그려지므로 창 크기로 나눠 맞춘다.
void ToHudCoordinates(double x, double y, float& outX, float& outY)
{
	int width = 0;
	int height = 0;
	glfwGetWindowSize(g_Window, &width, &height);
	const float scaleX = (width > 0) ? static_cast<float>(WINDOW_WIDTH) / width : 1.0f;
	const float scaleY = (height > 0) ? static_cast<float>(WINDOW_HEIGHT) / height : 1.0f;
	outX = static_cast<float>(x) * scaleX - WINDOW_WIDTH * 0.5f;
	outY = WINDOW_HEIGHT * 0.5f - static_cast<float>(y) * scaleY;
}

void MouseInput(GLFWwindow* window, int button, int action, int /*mods*/)
{
	double x = 0.0;
	double y = 0.0;
	glfwGetCursorPos(window, &x, &y);
	float hudX = 0.0f;
	float hudY = 0.0f;
	ToHudCoordinates(x, y, hudX, hudY);

	const int which = (button == GLFW_MOUSE_BUTTON_LEFT) ? Input::kMouseLeft
	                : (button == GLFW_MOUSE_BUTTON_RIGHT) ? Input::kMouseRight : -1;
	if (which >= 0)
	{
		g_Input.OnMouseButton(which, action == GLFW_PRESS, hudX, hudY);
	}
}

void MouseMotion(GLFWwindow* /*window*/, double x, double y)
{
	float hudX = 0.0f;
	float hudY = 0.0f;
	ToHudCoordinates(x, y, hudX, hudY);
	g_Input.OnMouseMove(hudX, hudY);
}

// 휠 한 칸이 1. 트랙패드는 GLFW가 잘게 나눠 준다(macOS는 픽셀의 1/10).
void ScrollInput(GLFWwindow* /*window*/, double /*x*/, double y)
{
	g_Input.OnWheel(static_cast<float>(y));
}

// 켜고 끄는 개발용 키. 누른 순간 한 번만 먹는다. 게임 조작으로 넘기지 않으면 true.
bool HandleToggleKey(unsigned char key)
{
	if (key == 27)  // ESC — 열린 창(지도 · 가방 · 거래)이 있으면 그것부터 닫는다
	{
		if (!g_Game.CloseOverlay())
		{
			glfwSetWindowShouldClose(g_Window, GLFW_TRUE);
		}
		return true;
	}

	// 후처리 전후를 바로 비교할 수 있게 한다. (P는 파티 창이 쓴다)
	if (key == 'o')
	{
		g_Post.SetEnabled(!g_Post.IsEnabled());
		std::cout << "후처리 " << (g_Post.IsEnabled() ? "켜짐" : "꺼짐") << "\n";
		return true;
	}
	// 모아 그리기 전후를 바로 비교할 수 있게 한다.
	// 켜고 끌 때 드로우 콜이 어떻게 바뀌는지가 다음 [성능] 줄에 바로 나온다.
	if (key == 'b')
	{
		g_Renderer->SetBatching(!g_Renderer->IsBatching());
		std::cout << "모아 그리기 " << (g_Renderer->IsBatching() ? "켜짐" : "꺼짐") << "\n";
		return true;
	}
	// 어둠 위의 연무를 켜고 끈다. 있을 때와 없을 때를 바로 비교할 수 있게.
	if (key == 'g')
	{
		g_Game.ToggleMist();
		std::cout << "연무 " << (g_Game.IsMistVisible() ? "켜짐" : "꺼짐") << "\n";
		return true;
	}
	// 3D 모델과 예전의 2D 그림을 오간다. 같은 자리에서 바로 견줄 수 있게.
	if (key == 'v')
	{
		g_Game.ToggleModels();
		return true;
	}
	if (key == 't')
	{
		g_Post.settings.toneMapper = 1 - g_Post.settings.toneMapper;
		std::cout << "톤 매핑: " << (g_Post.settings.toneMapper == 1 ? "ACES" : "어깨 곡선") << "\n";
		return true;
	}
	return false;
}

//
// GLFW의 키 번호를 게임이 쓰는 글자로 바꾼다.
//
// GLFW는 키를 글자가 아니라 키보드 위의 자리(미국 배열 기준)로 알려 준다.
// 그래서 한글 입력 상태에서 F 자리를 누르면 'ㄹ'이 아니라 GLFW_KEY_F가 온다 —
// 예전에 macOS에서 따로 키보드를 읽던 일(PhysicalKeyboard.mm)이 필요 없어졌다.
//
unsigned char ToGameKey(int key)
{
	if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z)
	{
		return static_cast<unsigned char>('a' + (key - GLFW_KEY_A));
	}
	if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9)
	{
		return static_cast<unsigned char>('0' + (key - GLFW_KEY_0));
	}
	if (key >= GLFW_KEY_KP_0 && key <= GLFW_KEY_KP_9)
	{
		return static_cast<unsigned char>('0' + (key - GLFW_KEY_KP_0));
	}
	switch (key)
	{
	case GLFW_KEY_SPACE:       return ' ';
	case GLFW_KEY_TAB:         return '\t';   // 누르고 있는 동안 상태 창
	case GLFW_KEY_ESCAPE:      return 27;
	case GLFW_KEY_EQUAL:       return '=';    // 큰 지도 확대
	case GLFW_KEY_KP_ADD:      return '=';
	case GLFW_KEY_MINUS:       return '-';    // 큰 지도 축소
	case GLFW_KEY_KP_SUBTRACT: return '-';
	default:                   return 0;
	}
}

int ToSpecialKey(int key)
{
	switch (key)
	{
	case GLFW_KEY_LEFT:  return Input::kKeyLeft;
	case GLFW_KEY_RIGHT: return Input::kKeyRight;
	case GLFW_KEY_UP:    return Input::kKeyUp;
	case GLFW_KEY_DOWN:  return Input::kKeyDown;
	case GLFW_KEY_LEFT_SHIFT:
	case GLFW_KEY_RIGHT_SHIFT:
		return Input::kKeyShift;
	default:             return -1;
	}
}

void KeyInput(GLFWwindow* /*window*/, int key, int /*scancode*/, int action, int mods)
{
	// 누르고 있을 때 반복해 들어오는 것은 버린다(GLUT의 glutIgnoreKeyRepeat와 같다).
	if (action == GLFW_REPEAT)
	{
		return;
	}
	const bool down = (action == GLFW_PRESS);

	const int special = ToSpecialKey(key);
	if (special >= 0)
	{
		if (down) { g_Input.OnSpecialKeyDown(special); }
		else      { g_Input.OnSpecialKeyUp(special); }
		return;
	}

	const unsigned char ascii = ToGameKey(key);
	if (ascii == 0)
	{
		return;
	}

	if (down)
	{
		// ⌘ · Ctrl과 함께 누른 것은 단축키다(⌘Q는 GLFW의 메뉴가 받는다). 게임 조작이 아니다.
		if ((mods & (GLFW_MOD_SUPER | GLFW_MOD_CONTROL)) != 0)
		{
			return;
		}
		if (HandleToggleKey(ascii))
		{
			return;
		}
		g_Input.OnKeyDown(ascii);
	}
	else
	{
		// 떼는 것은 언제나 전한다. 누른 채 ⌘를 눌렀다 떼도 키가 붙어 있지 않게.
		g_Input.OnKeyUp(ascii);
	}
}

// 창을 놓치면 누르고 있던 키가 떼어졌다는 소식을 못 받는다. 다 뗀 것으로 친다.
void FocusInput(GLFWwindow* /*window*/, int focused)
{
	if (!focused)
	{
		g_Input.ReleaseAll();
	}
}

// 실행이 끝날 때 처음부터 끝까지의 요약을 한 줄 남긴다.
// ESC로 나가든 창을 닫든 같은 자리에서 불린다.
void PrintSessionSummary()
{
	const std::string summary = g_Profiler.SessionSummary();
	if (!summary.empty())
	{
		std::cout << summary << std::endl;
	}
}

// 프레임버퍼(픽셀) 크기가 바뀌었다. 창 크기(화면 좌표)와 다를 수 있다.
void Reshape(GLFWwindow* /*window*/, int width, int height)
{
	if (width <= 0 || height <= 0)
	{
		return;   // 최소화하면 0이 온다
	}
	glViewport(0, 0, width, height);
	g_Post.Resize(width, height);
}

void PrintGlfwError(int code, const char* description)
{
	std::cout << "GLFW 오류 " << code << ": " << (description != NULL ? description : "") << "\n";
}

int main(int argc, char **argv)
{
	// 섬은 실행할 때마다 새로 만들어진다. 같은 섬을 다시 보고 싶으면 --seed로 씨앗을 준다.
	unsigned int seed = static_cast<unsigned int>(std::time(NULL)) ^ static_cast<unsigned int>(std::clock() * 2654435761u);

	for (int i = 1; i < argc - 1; ++i)
	{
		if (std::strcmp(argv[i], "--shot") == 0)
		{
			g_ShotMode = true;
			g_ShotPath = argv[i + 1];
		}
		else if (std::strcmp(argv[i], "--seed") == 0)
		{
			seed = static_cast<unsigned int>(std::strtoul(argv[i + 1], NULL, 10));
		}
		else if (std::strcmp(argv[i], "--perf") == 0)
		{
			g_PerfLogPath = argv[i + 1];
		}
		else if (std::strcmp(argv[i], "--port") == 0)
		{
			g_MonitorPort = static_cast<int>(std::strtol(argv[i + 1], NULL, 10));
		}
	}

	for (int i = 1; i < argc; ++i)
	{
		if (std::strcmp(argv[i], "--shot-house") == 0) { g_ShotHouse = true; }
		if (std::strcmp(argv[i], "--shot-night") == 0) { g_ShotNight = true; }
		if (std::strcmp(argv[i], "--shot-2d") == 0)    { g_Shot2D = true; }
		if (std::strcmp(argv[i], "--shot-search") == 0)  { g_ShotSearch = 1; }
		if (std::strcmp(argv[i], "--shot-sleeper") == 0) { g_ShotSearch = 2; }
		if (std::strcmp(argv[i], "--nobatch") == 0)
		{
			g_StartBatching = false;
		}
	}

	// ── 창과 OpenGL 컨텍스트(GLFW) ──
	glfwSetErrorCallback(PrintGlfwError);
	if (!glfwInit())
	{
		std::cout << "GLFW를 시작하지 못했습니다.\n";
		return 1;
	}

	// 셰이더가 GLSL 330이라 OpenGL 3.3이 있어야 한다.
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_DEPTH_BITS, 24);
	glfwWindowHint(GLFW_DOUBLEBUFFER, GLFW_TRUE);
#if defined(__APPLE__)
	// macOS는 GLSL 330을 코어 프로파일로만 준다(GLUT_3_2_CORE_PROFILE과 같다).
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
	glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
	// GLUT처럼 레티나 화면에서도 960x640 픽셀로 그린다. 켜면 같은 창에 픽셀이 네 배라
	// 후처리(번짐 · 톤 매핑)가 네 배로 비싸진다.
	glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_FALSE);
#endif
	// Windows는 freeglut처럼 프로파일을 정하지 않는다(호환 프로파일, 3.3 이상).

	g_Window = glfwCreateWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "Bell Reach - Prototype M1", NULL, NULL);
	if (g_Window == NULL)
	{
		std::cout << "창을 만들지 못했습니다. OpenGL 3.3을 지원하는 그래픽 드라이버가 필요합니다.\n";
		glfwTerminate();
		return 1;
	}
	glfwMakeContextCurrent(g_Window);

	// 화면 주사율에 맞춰 그린다(수직 동기). GLUT 때와 같이 60fps로 돈다.
	glfwSwapInterval(1);

#if !defined(__APPLE__)
	glewExperimental = GL_TRUE;   // 코어 프로파일의 함수까지 빠짐없이 읽는다
#endif
	glewInit();
	if (glewIsSupported("GL_VERSION_3_0"))
	{
		std::cout << "GLEW Version is 3.0\n";
	}
	else
	{
		std::cout << "GLEW 3.0 not supported\n";
	}

	// Initialize Renderer
	g_Renderer = new Renderer(WINDOW_WIDTH, WINDOW_HEIGHT);
	g_Renderer->SetBatching(g_StartBatching);
	g_Profiler.SetLogPath(g_PerfLogPath);
	std::cout << "성능 기록: " << g_PerfLogPath
	          << "   (B = 모아 그리기 켜고 끄기, O = 후처리)\n";
	std::atexit(PrintSessionSummary);

	if (g_MonitorPort > 0 && g_Monitor.Start(g_MonitorPort, "./Monitor"))
	{
		std::cout << "모니터: http://localhost:" << g_MonitorPort << "\n";
	}
	else if (g_MonitorPort > 0)
	{
		std::cout << "모니터를 띄우지 못했습니다(포트 " << g_MonitorPort
		          << "가 이미 쓰이는 중일 수 있습니다). 게임은 그대로 돌아갑니다.\n";
	}
	if (!g_Renderer->IsInitialized())
	{
		std::cout << "Renderer could not be initialized.. \n";
		return 1;
	}

	g_Game.Initialize(WINDOW_WIDTH, WINDOW_HEIGHT, seed);
	std::cout << "섬의 씨앗: " << seed << "   (같은 섬을 다시 만들려면 --seed " << seed << ")\n";

	// 후처리 버퍼는 창의 논리 크기가 아니라 실제 프레임버퍼 크기로 만든다.
	GLint viewport[4] = { 0, 0, 0, 0 };
	glGetIntegerv(GL_VIEWPORT, viewport);
	const int framebufferWidth = viewport[2] > 0 ? viewport[2] : WINDOW_WIDTH;
	const int framebufferHeight = viewport[3] > 0 ? viewport[3] : WINDOW_HEIGHT;
	g_Post.Initialize(g_Renderer, framebufferWidth, framebufferHeight);

	std::cout
		<< "\n  ── 조작 ─────────────────────────────────\n"
		<< "   WASD / 화살표   걷는다\n"
		<< "   F               불씨를 쏜다 — 가까운 적을 저절로 노린다 (누르고 있으면 연사)\n"
		<< "   Space           말을 건다 · 대사 넘기기 · 종을 당긴다(누르고 있을 것)\n"
		<< "   E               화톳불을 내려놓는다 (3개)\n"
		<< "   1~9             단축칸의 물건을 쓴다\n"
		<< "   I               가방 · 파티 (끌어다 단축칸에 놓기, 우클릭으로 쓰기)\n"
		<< "   P               파티 창 (W S · 화살표로 고르기, 보내기)\n"
		<< "   M               큰 지도 (끌어서 옮기기, 휠 · +/- 로 확대)\n"
		<< "   Tab             누르고 있는 동안 상태 창 (공격력 · 스킬 · 되찾은 사람들)\n"
		<< "   G               어둠 위의 연무 켜기/끄기\n"
		<< "   B               모아 그리기 켜기/끄기 (성능 비교)\n"
		<< "   O               후처리 켜기/끄기 (전후 비교)\n"
		<< "   V               3D 모델 / 2D 그림 전환\n"
		<< "   T               톤 매핑 전환 (어깨 곡선 / ACES)\n"
		<< "   ESC             열린 창을 닫는다 · 없으면 끝낸다\n"
		<< "\n  ── 한 바퀴 ──────────────────────────────\n"
		<< "   1. 연기 너머로 종탑과 굳은 사람이 희미하게 보인다.\n"
		<< "      까마귀가 앉아 있으면 아직 침묵한 종탑이다.\n"
		<< "   2. 굳은 사람 곁에 서서 등불을 2초쯤 비추면 색이 돌아온다.\n"
		<< "      등불은 내가 선 자리만 밝히므로, 떠나면 다시 식는다.\n"
		<< "   3. 색이 다 돌아와 머리 위에 불씨가 뜨면 Space로 말을 건다.\n"
		<< "      이야기를 끝까지 들으면 그가 종탑 방향을 알려 주고,\n"
		<< "      당신이 지나온 길을 따라오기 시작한다.\n"
		<< "      어둠 속에 오래 두면 다시 색이 빠지고 결국 멈춘다.\n"
		<< "   4. 둘이 함께 종탑에 붙어 Space를 끝까지 누르고 있으면\n"
		<< "      종이 울리고 그 일대가 영구히 밝아진다.\n"
		<< "      큰 종은 혼자 울릴 수 없다.\n"
		<< "\n  ── 싸움 ──────────────────────────────────\n"
		<< "   · 어둠 속에서 그림자들이 나타난다. 불빛 안에서는 발이 느려지고,\n"
		<< "     종을 울린 곳에는 들어오지 못한다.\n"
		<< "   · 쓰러진 자리에 떨어진 영혼석을 주우면 레벨이 오른다.\n"
		<< "     레벨이 오르면 체력, 불씨의 위력과 연사 속도, 사거리가 늘고\n"
		<< "     5레벨마다 불씨가 하나씩 더 나간다.\n"
		<< "   · 강화석은 무기를, 회복약은 체력을, 자석은 10초 동안 주변의 것을 모두 끌어온다.\n"
		<< "   · 종탑 앞의 종탑지기를 쓰러뜨려야 종을 울릴 수 있다.\n"
		<< "     종탑지기가 흩뿌리는 어둠 구슬은 집 벽과 나무에 막힌다.\n\n";

	glfwSetKeyCallback(g_Window, KeyInput);
	glfwSetMouseButtonCallback(g_Window, MouseInput);
	glfwSetCursorPosCallback(g_Window, MouseMotion);   // 끌 때도, 그냥 움직일 때도
	glfwSetScrollCallback(g_Window, ScrollInput);
	glfwSetFramebufferSizeCallback(g_Window, Reshape);
	glfwSetWindowFocusCallback(g_Window, FocusInput);

	// ── 한 프레임 ── 입력을 받고, 세계를 굴리고, 그리고, 화면에 올린다.
	// GLUT의 Idle → Display와 같은 순서다. 수직 동기가 이 고리의 박자를 맞춘다.
	g_PreviousTime = glfwGetTime();
	while (!glfwWindowShouldClose(g_Window))
	{
		glfwPollEvents();
		Idle();
		if (glfwWindowShouldClose(g_Window))
		{
			break;   // 이번 입력에 ESC를 눌렀다
		}
		RenderScene();
	}

	// 컨텍스트가 살아 있을 때 GL 자원을 내려놓는다.
	delete g_Renderer;
	g_Renderer = NULL;
	glfwDestroyWindow(g_Window);
	glfwTerminate();

	return 0;
}
