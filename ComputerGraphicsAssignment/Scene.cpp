#include "Scene.h"

// How deep each constant buffer ring is: the most meshes drawn with one shader
// in a frame, times the number of frames the GPU can be behind (slide 119 of
// the GPU Drawing lecture).
static const unsigned int MAX_DRAW_CALLS = 1024;

// The plane from slide 22 is 30 x 30 world units. That is enormous next to the
// 2 unit cube from slide 28, and at the camera distance from slide 25 it fills
// the whole lower half of the window. Slide 26 shows the plane as a small slab
// floating in the middle of the frame, so it is scaled down through the world
// matrix - which is exactly what the world matrix is for, and it keeps the
// floor in proportion with the cube that gets added next (slides 27 - 31).
//
// Set this to 1.0f to see the full sized 30 x 30 floor.
static const float PLANE_SCALE = 0.1f;

// Plane the size the lecture uses (slide 22): 30 x 30 around the origin, lying
// in the y = 0 plane.
static STATIC_VERTEX addVertex(Vec3 p, Vec3 n, float tu, float tv)
{
	STATIC_VERTEX v;
	v.pos = p;
	v.normal = n;
	v.tangent = Vec4(0, 0, 0, 1.0f);	// not used yet
	v.tu = tu;
	v.tv = tv;
	return v;
}

bool Scene::init(Core* core, ShaderManager& shaderManager)
{
	// The mesh shader has a vertex shader and a pixel shader in one file
	// (slides 17 - 20)
	meshVertexShader = shaderManager.get("meshVS", "MeshShader.txt", "VS", "vs_5_0");
	meshPixelShader = shaderManager.get("meshPS", "MeshShader.txt", "PS", "ps_5_0");

	if (meshVertexShader == nullptr || meshPixelShader == nullptr)
		return false;

	// Inspect the compiled shaders and build a constant buffer for each
	// cbuffer they declare (slides 111 - 124 of the GPU Drawing lecture)
	if (!meshVertexShader->reflect(core, MAX_DRAW_CALLS, false, true))
		return false;
	if (!meshPixelShader->reflect(core, MAX_DRAW_CALLS, true))
		return false;

	// --- the plane (slides 21 - 22) ------------------------------------
	std::vector<STATIC_VERTEX> vertices;
	vertices.push_back(addVertex(Vec3(-15, 0, -15), Vec3(0, 1, 0), 0, 0));
	vertices.push_back(addVertex(Vec3(15, 0, -15), Vec3(0, 1, 0), 1, 0));
	vertices.push_back(addVertex(Vec3(-15, 0, 15), Vec3(0, 1, 0), 0, 1));
	vertices.push_back(addVertex(Vec3(15, 0, 15), Vec3(0, 1, 0), 1, 1));

	// Two triangles: (2,1,0) and (1,2,3)
	std::vector<unsigned int> indices = { 2, 1, 0, 1, 2, 3 };

	mesh.init(core, vertices, indices);

	// The plane needs its own pipeline state, because it uses different
	// shaders and a different vertex layout (slide 23)
	psos.createPSO(core, "Mesh", meshVertexShader->blob, meshPixelShader->blob, mesh.inputLayoutDesc);

	return true;
}

void Scene::update(float dt, float width, float height)
{
	time += dt;

	// Camera orbiting the plane (slide 25)
	const Vec3 cameraPosition(11.0f * cosf(time), 5.0f, 11.0f * sinf(time));
	view = Matrix::LookAt(cameraPosition, Vec3(0, 1, 0), Vec3(0, 1, 0));

	// Aspect ratio comes from the window, so the plane is not stretched
	projection = Matrix::Perspective(45.0f, width / height, 0.1f, 100.0f);

	// Column vector convention: A * B applies B first
	viewProjection = projection * view;

	world = Matrix::Scaling(PLANE_SCALE);
}

void Scene::draw(Core* core)
{
	// Viewport, scissor rect and root signature (slide 71)
	core->beginRenderPass();

	// W and VP go into the mesh shader's constant buffer, by name (slide 23)
	meshVertexShader->update("staticMeshBuffer", "W", &world);
	meshVertexShader->update("staticMeshBuffer", "VP", &viewProjection);
	meshVertexShader->apply(core);

	// Bind the pipeline state and draw the mesh (slides 89 - 90)
	psos.bind(core, "Mesh");
	mesh.draw(core);
}

