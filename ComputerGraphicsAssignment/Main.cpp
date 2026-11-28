#include <iostream>
#include <Windows.h>

#include "Window.h"
#include "Core.h"
#include "Scene.h"
#include "ShaderManager.h"
#include "Timer.h"

extern "C" {
	_declspec (dllexport) DWORD NvOptimusEnablement = 0x00000001;
}

int WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
	PSTR lpCmdLine, int nCmdShow)
{
	Window win;
	win.create(1024, 640, "My Window", 1.0f, false);

	Core core;
	core.init(win.hwnd, win.width, win.height);

	// Shaders are loaded on demand and cached (slides 93 - 95)
	ShaderManager shaderManager;

	// Everything needed to draw: geometry + pipeline state + constant buffer
	Scene scene;
	if (!scene.init(&core, shaderManager))
		return 1;

	const float width = static_cast<float>(win.width);
	const float height = static_cast<float>(win.height);

	Timer timer;

	while (true)
	{
		// Clear, draw the primitive, present (slide 91)
		core.beginFrame();
		win.processMessages();
		if (win.keys[VK_ESCAPE] == true)
		{
			break;
		}

		scene.update(timer.dt(), width, height);
		scene.draw(&core);

		core.finishFrame();
	}

	// Make sure all GPU work has completed before the objects are destroyed
	core.flushGraphicsQueue();

	return 0;
}
