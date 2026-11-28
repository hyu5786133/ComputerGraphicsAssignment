#pragma once

#include <Windows.h>

#include "ConstantBuffer.h"
#include "Core.h"
#include "Math.h"
#include "PSO.h"
#include "ShaderManager.h"
#include "Triangle.h"

// ---------------------------------------------------------------------------
// Scene
//
// Everything that is needed to draw: the geometry, the pipeline state that
// matches it, and the constant buffer that feeds the shaders. Main just turns
// the crank on it once per frame, which keeps WinMain short (slides 90, 106).
// ---------------------------------------------------------------------------

// What the CPU sends to the pixel shader every frame (slides 100 and 108). It
// has to match the cbuffer in PixelShader.txt:
//
//   float  time;        // 4 bytes
//   float  padding[3];  // pads time out to 16 bytes, where lights[] starts
//   float2 lights[4];   // each array element in a cbuffer starts on a 16 byte
//                       // boundary, so one Vec4 per light matches
//
// alignas(16) matches the HLSL constant buffer packing rules.
struct alignas(16) ConstantBufferData
{
	float time;
	float padding[3];
	Vec4 lights[4];
};

class Scene
{
public:
	// Compiles the shaders through the manager and builds the pipeline state
	bool init(Core* core, ShaderManager& shaderManager);

	// Update the animation and fill in the CPU side constant buffer
	void update(float dt, float width, float height);

	// Record the draw calls for this frame
	void draw(Core* core);

private:
	ScreenSpaceTriangle triangle;
	PSOManager psos;
	ConstantBuffer constantBuffer;
	ConstantBufferData constantBufferData = {};
	float time = 0.0f;
};
