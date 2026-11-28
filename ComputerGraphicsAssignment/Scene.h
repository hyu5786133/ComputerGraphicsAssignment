#pragma once

#include <Windows.h>

#include "ConstantBuffer.h"
#include "Core.h"
#include "Math.h"
#include "PSO.h"
#include "Shader.h"
#include "ShaderManager.h"
#include "Triangle.h"

// ---------------------------------------------------------------------------
// Scene
//
// Everything that is needed to draw: the geometry, the pipeline state that
// matches it, and the shaders (which own their reflected constant buffers).
// Main just turns the crank on it once per frame (slides 90, 106, 123).
// ---------------------------------------------------------------------------
class Scene
{
public:
	// Compiles the shaders through the manager, reflects their constant
	// buffers and builds the pipeline state
	bool init(Core* core, ShaderManager& shaderManager);

	// Update the animation
	void update(float dt, float width, float height);

	// Fill the constant buffer and record the draw calls for this frame
	void draw(Core* core);

private:
	ScreenSpaceTriangle triangle;
	PSOManager psos;

	Shader* vertexShader = nullptr;
	Shader* pixelShader = nullptr;

	// The CPU side values. There is no struct mirroring the shader any more:
	// the names and offsets come from the reflection, so these are just the
	// values that get copied in by name.
	float time = 0.0f;
	Vec4 lights[4] = {};
};
