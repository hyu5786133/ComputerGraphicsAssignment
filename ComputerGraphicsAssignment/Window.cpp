#include <Windows.h>
#include "Window.h"

Window* window = nullptr;

void Window::create(int window_width, int window_height, std::string window_name, float zoom, bool window_fullscreen)
{
	WNDCLASSEX wc;
	hinstance = GetModuleHandle(NULL);
	name = window_name;
	wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
	wc.lpfnWndProc = WndProc;
	wc.cbClsExtra = 0;
	wc.cbWndExtra = 0;
	wc.hInstance = hinstance;
	wc.hIcon = LoadIcon(NULL, IDI_WINLOGO);
	wc.hIconSm = wc.hIcon;
	wc.hCursor = LoadCursor(NULL, IDC_ARROW);
	wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
	wc.lpszMenuName = NULL;
	std::wstring wname = std::wstring(name.begin(), name.end());
	wc.lpszClassName = wname.c_str();
	wc.cbSize = sizeof(WNDCLASSEX);
	RegisterClassEx(&wc);

	invZoom = 1.0f / zoom;

	// The size the caller asks for is the size of the *client area* - the part
	// we render into - so the window has to be grown by the borders, and the
	// swapchain ends up exactly the same size as the client area.
	width = (int)(window_width * zoom);
	height = (int)(window_height * zoom);

	DWORD style;
	int x, y, w, h;
	if (window_fullscreen)
	{
		style = WS_POPUP | WS_VISIBLE;
		x = 0;
		y = 0;
		w = GetSystemMetrics(SM_CXSCREEN);
		h = GetSystemMetrics(SM_CYSCREEN);
		width = w;
		height = h;
	}
	else
	{
		style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
		RECT wr = { 0, 0, width, height };
		AdjustWindowRect(&wr, style, FALSE);
		x = window_x;
		y = window_y;
		w = wr.right - wr.left;
		h = wr.bottom - wr.top;
	}

	// Set the global before the window exists: WndProc can be called while
	// CreateWindowEx is still running and it must not see a null pointer.
	window = this;

	hwnd = CreateWindowEx(WS_EX_APPWINDOW, wname.c_str(), wname.c_str(), style,
		x, y, w, h, NULL, NULL, hinstance, this);

	ShowWindow(hwnd, SW_SHOW);
	SetForegroundWindow(hwnd);
	SetFocus(hwnd);
	UpdateWindow(hwnd);
}

LRESULT CALLBACK Window::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	// Messages can arrive before create() has finished setting the global up
	if (!window)
		return DefWindowProc(hwnd, msg, wParam, lParam);

	switch (msg)
	{
	case WM_DESTROY:
	{
		PostQuitMessage(0);
		exit(0);
		return 0;
	}
	case WM_CLOSE:
	{
		PostQuitMessage(0);
		exit(0);
		return 0;
	}
	case WM_KEYDOWN:
	{
		window -> keys[(unsigned int)wParam] = true;
		window -> keyDown[(unsigned int)wParam] = true;
		return 0;
	}
	case WM_KEYUP:
	{
		window -> keys[(unsigned int)wParam] = false;
		return 0;
	}
	case WM_LBUTTONDOWN:
	{
		window -> updateMouse(WINDOW_GET_X_LPARAM(lParam), WINDOW_GET_Y_LPARAM(lParam));
		window -> mouseButtons[0] = true;
		return 0;
	}
	case WM_LBUTTONUP:
	{
		window -> updateMouse(WINDOW_GET_X_LPARAM(lParam), WINDOW_GET_Y_LPARAM(lParam));
		window -> mouseButtons[0] = false;
		return 0;
	}
	case WM_RBUTTONDOWN:
	{
		window -> updateMouse(WINDOW_GET_X_LPARAM(lParam), WINDOW_GET_Y_LPARAM(lParam));
		window -> mouseButtons[2] = true;
		return 0;
	}
	case WM_RBUTTONUP:
	{
		window -> updateMouse(WINDOW_GET_X_LPARAM(lParam), WINDOW_GET_Y_LPARAM(lParam));
		window -> mouseButtons[2] = false;
		return 0;
	}
	case WM_MBUTTONDOWN:
	{
		window -> updateMouse(WINDOW_GET_X_LPARAM(lParam), WINDOW_GET_Y_LPARAM(lParam));
		window -> mouseButtons[1] = true;
		return 0;
	}
	case WM_MBUTTONUP:
	{
		window -> updateMouse(WINDOW_GET_X_LPARAM(lParam), WINDOW_GET_Y_LPARAM(lParam));
		window -> mouseButtons[1] = false;
		return 0;
	}
	case WM_MOUSEMOVE:
	{
		window -> updateMouse(WINDOW_GET_X_LPARAM(lParam), WINDOW_GET_Y_LPARAM(lParam));
		return 0;
	}
	case WM_MOUSEWHEEL:
	{
		window -> mouseWheel += GET_WHEEL_DELTA_WPARAM(wParam);
		return 0;
	}
	default:
	{
		return DefWindowProc(hwnd, msg, wParam, lParam);
	}
	}	
}

void Window::processMessages() {
	MSG msg;
	ZeroMemory(&msg, sizeof(MSG));
	while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}
}

void Window::updateMouse(int x, int y)
{
	mousex = x;
	mousey = y;
}
