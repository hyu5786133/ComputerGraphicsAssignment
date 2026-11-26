#include <iostream>
#include <Windows.h>

#include "Window.h"
#include "Core.h"
#include "Math.h"
#include "Shader.h"
#include "PSO.h"
#include "Triangle.h"
#include "ConstantBuffer.h"
#include "Timer.h"

extern "C" {
	_declspec (dllexport) DWORD NvOptimusEnablement = 0x00000001;
}

// What the CPU sends to the shader every frame (slide 100). It has to match
// the cbuffer in PixelShader.txt, and alignas(16) matches HLSL constant buffer
// packing rules.
struct alignas(16) ConstantBufferData
{
	float time;
};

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

	// Pipeline state object (slides 72 - 90)
	PSOManager psos;
	psos.createPSO(&core, "Triangle", vertexShader.blob, pixelShader.blob, triangle.inputLayoutDesc);

	// Constant buffer with one slot per frame in flight (slides 96 - 99)
	ConstantBuffer constantBuffer;
	constantBuffer.init(&core, sizeof(ConstantBufferData), Core::BUFFER_COUNT);

	ConstantBufferData constantBufferData = {};
	constantBufferData.time = 0.0f;

	Timer timer;

	while (true)
	{
		core.beginFrame();
		win.processMessages();
		if (win.keys[VK_ESCAPE] == true)
		{
			break;
		}

		// Advance the pulse (slide 100). beginFrame() has already waited for
		// this frame's backbuffer, so its constant buffer slot is free to write.
		constantBufferData.time += timer.dt();

		// Draw (slide 106)
		core.beginRenderPass();
		constantBuffer.update(&constantBufferData, sizeof(ConstantBufferData), core.frameIndex());
		core.getCommandList()->SetGraphicsRootConstantBufferView(1,
			constantBuffer.getGPUAddress(core.frameIndex()));
		psos.bind(&core, "Triangle");
		triangle.draw(&core);

		core.finishFrame();
	}

	// Make sure all GPU work has completed before the objects are destroyed
	core.flushGraphicsQueue();

	return 0;
}
