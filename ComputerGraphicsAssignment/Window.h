#pragma once

#include <Windows.h>
#include <string>

#define WINDOW_GET_X_LPARAM( lp ) (( int )( short ) LOWORD( lp ))
#define WINDOW_GET_Y_LPARAM( lp ) (( int )( short ) HIWORD( lp ))

class Window 
{
public:
	std::string name;
	HWND hwnd = NULL;
	HINSTANCE hinstance = NULL;

	float invZoom = 1.0f;

	// size of the client area (what we actually render into) and where the
	// window sits on the screen
	int width = 0;
	int height = 0;
	int window_x = 0;
	int window_y = 0;

	// input state; the arrays start zeroed so keys[] does not contain garbage
	bool keys[256] = {};
	int mousex = 0;
	int mousey = 0;
	bool mouseButtons[3] = {};
	int mouseWheel = 0;
	bool useMouseClip = false;
	
	void updateMouse(int x, int y);

	static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

	void create(int window_width, int window_height, const std::string window_name, float zoom, bool window_fullscreen);
	void processMessages();
};
