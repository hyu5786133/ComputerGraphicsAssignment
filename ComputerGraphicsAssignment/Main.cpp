#include <algorithm>
#include <iostream>
#include <Windows.h>
#include <string>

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
	win.create(1920, 1080, "My Window", 1.0f, false);

	Core core;
	core.init(win.hwnd, win.width, win.height);

	// Shaders are loaded on demand and cached (slides 93 - 95)
	ShaderManager shaderManager;

	// Everything needed to draw: geometry + pipeline state + constant buffer
	Scene scene;
	if (!scene.init(&core, shaderManager))
		return 1;

	Timer timer;
	float frameTimer = 0.0f;
	int frameCount = 0;
	float framesPerSecond = 0.0f;

	bool paused = false;

	while (true)
	{
		// Clear, draw the primitives, present (slide 91)
		core.beginFrame();
		win.processMessages();

		// Escape pauses and resumes; from the pause menu Q leaves the game
		if (win.keyDown[VK_ESCAPE] == true)
		{
			paused = !paused;
		}

		if (paused && win.keyDown['Q'] == true)
		{
			break;
		}

		// F1 cycles shadows / shadows + ambient occlusion, for the measurements
		if (win.keyDown[VK_F1] == true)
		{
			scene.cycleShadowMode();
		}

		// A frame spent in the menu must not turn into one huge step when the
		// game resumes, so the timestep is clamped
		const float dt = std::min(timer.dt(), 0.1f);

		scene.setPaused(paused);

		if (!paused)
		{
			scene.update(dt, win);
		}

		scene.draw(&core);

		// One key press must survive until the game has seen it
		win.clearFrameInput();

		// Frame rate, for the report's performance section
		frameTimer += dt;
		frameCount++;

		if (frameTimer >= 0.5f)
		{
			framesPerSecond = frameCount / frameTimer;
			frameTimer = 0.0f;
			frameCount = 0;
		}

		// Show the current animation state in the title bar, so it is obvious
		// what the state machine is doing (and it is easy to screenshot)
		const std::string title = "My Window - HP " + std::to_string((int)scene.playerHealth())
			+ " | enemies " + std::to_string(scene.aliveEnemies()) + "/" + std::to_string(scene.characterCount())
			+ " | ammo " + std::to_string(scene.ammoInMagazine()) + "/" + std::to_string(scene.ammoInReserve())
			+ (scene.weaponReloading() ? " RELOADING" : "")
			+ " | " + scene.shadowModeName()
			+ " | " + std::to_string((int)framesPerSecond) + " fps"
			+ " | " + scene.gripDebugString()
			+ " | pos " + std::to_string((int)scene.playerPosition().x)
			+ "," + std::to_string((int)scene.playerPosition().y)
			+ "," + std::to_string((int)scene.playerPosition().z);
		SetWindowTextA(win.hwnd, title.c_str());

		core.finishFrame();
	}

	// Make sure all GPU work has completed before the objects are destroyed
	core.flushGraphicsQueue();

	return 0;
}


