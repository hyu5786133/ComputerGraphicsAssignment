#include "Scene.h"

// How deep each constant buffer ring is: the most meshes drawn with one shader
// in a frame, times the number of frames the GPU can be behind (slide 119).
static const unsigned int MAX_DRAW_CALLS = 1024;

bool Scene::init(Core* core, ShaderManager& shaderManager)
{
	// Ask the manager for the two shaders; they are compiled the first time
	// (slides 93 - 95)
	vertexShader = shaderManager.get("triangleVS", "VertexShader.txt", "VS", "vs_5_0");
	pixelShader = shaderManager.get("trianglePS", "PixelShader.txt", "PS", "ps_5_0");

	if (vertexShader == nullptr || pixelShader == nullptr)
		return false;

	// Inspect the compiled shaders and build a constant buffer for each
	// cbuffer they declare (slides 111 - 124)
	if (!vertexShader->reflect(core, MAX_DRAW_CALLS, false))
		return false;
	if (!pixelShader->reflect(core, MAX_DRAW_CALLS, true, true))
		return false;

	// Geometry (slides 14 - 23)
	triangle.init(core, &triangle.vertices[0], sizeof(PRIM_VERTEX), 3);

	// Pipeline state object (slides 72 - 90)
	psos.createPSO(core, "Triangle", vertexShader->blob, pixelShader->blob, triangle.inputLayoutDesc);

	return true;
}

void Scene::update(float dt, float width, float height)
{
	time += dt;

	// Four lights spinning over the triangle (slide 108). They are in screen
	// space: a circle around the centre of the window.
	for (int i = 0; i < 4; i++)
	{
		const float angle = time + (i * PI / 2.0f);
		lights[i] = Vec4(
			width * 0.5f + (cosf(angle) * (width * 0.3f)),
			height * 0.5f + (sinf(angle) * (height * 0.3f)),
			0.0f, 0.0f);
	}
}

void Scene::draw(Core* core)
{
	// Viewport, scissor rect and root signature (slide 71)
	core->beginRenderPass();

	// Fill the constant buffer by name - no CPU struct, the offsets come from
	// the reflection (slides 121 and 124). Only the bytes the shader uses are
	// copied, so "lights" writes 4 x (float2 + padding) and stops.
	pixelShader->update("bufferName", "time", &time);
	pixelShader->update("bufferName", "lights", lights);
	pixelShader->apply(core);

	// The vertex shader has no constant buffers at the moment, but binding
	// whatever it does have keeps this correct if one is added later.
	vertexShader->apply(core);

	// Bind the pipeline state and issue the draw (slides 89 - 90)
	psos.bind(core, "Triangle");
	triangle.draw(core);
}
