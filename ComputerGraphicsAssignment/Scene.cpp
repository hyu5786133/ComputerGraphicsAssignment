#include "Scene.h"

bool Scene::init(Core* core, ShaderManager& shaderManager)
{
	// Ask the manager for the two shaders; they are compiled the first time
	// (slides 93 - 95)
	Shader* vertexShader = shaderManager.get("triangleVS", "VertexShader.txt", "VS", "vs_5_0");
	Shader* pixelShader = shaderManager.get("trianglePS", "PixelShader.txt", "PS", "ps_5_0");

	if (vertexShader == nullptr || pixelShader == nullptr)
		return false;

	// Geometry (slides 14 - 23)
	triangle.init(core, &triangle.vertices[0], sizeof(PRIM_VERTEX), 3);

	// Pipeline state object (slides 72 - 90)
	psos.createPSO(core, "Triangle", vertexShader->blob, pixelShader->blob, triangle.inputLayoutDesc);

	// Constant buffer with one slot per frame in flight (slides 96 - 99)
	constantBuffer.init(core, sizeof(ConstantBufferData), Core::BUFFER_COUNT);

	return true;
}

void Scene::update(float dt, float width, float height)
{
	time += dt;
	constantBufferData.time = time;

	// Four lights spinning over the triangle (slide 108). They are in screen
	// space: a circle around the centre of the window.
	for (int i = 0; i < 4; i++)
	{
		const float angle = time + (i * PI / 2.0f);
		constantBufferData.lights[i] = Vec4(
			width * 0.5f + (cosf(angle) * (width * 0.3f)),
			height * 0.5f + (sinf(angle) * (height * 0.3f)),
			0.0f, 0.0f);
	}
}

void Scene::draw(Core* core)
{
	// Viewport, scissor rect and root signature (slide 71)
	core->beginRenderPass();

	// Send this frame's constants and bind them to the pixel shader's
	// constant buffer (index 1 in the root signature, slide 105)
	constantBuffer.update(&constantBufferData, sizeof(ConstantBufferData), core->frameIndex());
	core->getCommandList()->SetGraphicsRootConstantBufferView(1,
		constantBuffer.getGPUAddress(core->frameIndex()));

	// Bind the pipeline state and issue the draw (slides 89 - 90)
	psos.bind(core, "Triangle");
	triangle.draw(core);
}
