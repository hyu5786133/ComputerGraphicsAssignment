#include <iostream>
#include <Windows.h>

#include "Window.h"
#include "Core.h"
#include "Math.h"
#include "Shader.h"
#include "PSO.h"
#include "Triangle.h"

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

	// Compile the shaders (slides 59 - 67). They are plain .txt files, so the
	// working directory has to be the folder that contains them.
	Shader vertexShader;
	Shader pixelShader;
	if (!vertexShader.compileFromFile("VertexShader.txt", "VS", "vs_5_0"))
		return 1;
	if (!pixelShader.compileFromFile("PixelShader.txt", "PS", "ps_5_0"))
		return 1;

	// Geometry (slides 14 - 23)
	ScreenSpaceTriangle triangle;
	triangle.init(&core, &triangle.vertices[0], sizeof(PRIM_VERTEX), 3);

	// Pipeline state object (slides 72 - 90): shaders + vertex layout + root
	// signature + the fixed function state
	PSOManager psos;
	psos.createPSO(&core, "Triangle", vertexShader.blob, pixelShader.blob, triangle.inputLayoutDesc);

	while (true)
	{
		core.beginFrame();
		win.processMessages();
		if (win.keys[VK_ESCAPE] == true)
		{
			break;
		}

		// Draw: clear, draw primitive, present (slide 91)
		core.beginRenderPass();
		psos.bind(&core, "Triangle");
		triangle.draw(&core);

		core.finishFrame();
	}

	// Make sure all GPU work has completed before the objects are destroyed
	core.flushGraphicsQueue();

	return 0;
}
