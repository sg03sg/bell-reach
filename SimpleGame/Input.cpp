#include "stdafx.h"
#include "Input.h"

#include <cctype>

void Input::OnKeyDown(unsigned char key)
{
	m_Ascii[key] = true;
	m_Ascii[std::tolower(key)] = true;
}

void Input::OnKeyUp(unsigned char key)
{
	m_Ascii[key] = false;
	m_Ascii[std::tolower(key)] = false;
}

void Input::OnSpecialKeyDown(int key)
{
	if (key >= 0 && key < kSpecialKeys)
	{
		m_Special[key] = true;
	}
}

void Input::OnSpecialKeyUp(int key)
{
	if (key >= 0 && key < kSpecialKeys)
	{
		m_Special[key] = false;
	}
}

void Input::ReleaseAll()
{
	for (bool& key : m_Ascii)   { key = false; }
	for (bool& key : m_Special) { key = false; }
	for (bool& button : m_MouseDown) { button = false; }
}

bool Input::IsPressed(unsigned char key) const
{
	return m_Ascii[key];
}

bool Input::MoveLeft() const
{
	return m_Ascii['a'] || m_Special[kKeyLeft];
}

bool Input::MoveRight() const
{
	return m_Ascii['d'] || m_Special[kKeyRight];
}

bool Input::MoveUp() const
{
	return m_Ascii['w'] || m_Special[kKeyUp];
}

bool Input::MoveDown() const
{
	return m_Ascii['s'] || m_Special[kKeyDown];
}

bool Input::Interact() const
{
	return m_Ascii[' '];
}

bool Input::Attack() const
{
	return m_Ascii['f'];
}

bool Input::PlaceFire() const
{
	return m_Ascii['e'];
}

void Input::OnMouseButton(int button, bool down, float x, float y)
{
	m_MouseX = x;
	m_MouseY = y;
	if (button >= 0 && button < kMouseButtons)
	{
		m_MouseDown[button] = down;
	}
}

void Input::OnMouseMove(float x, float y)
{
	m_MouseX = x;
	m_MouseY = y;
}

void Input::OnWheel(float amount)
{
	m_Wheel += amount;
}
