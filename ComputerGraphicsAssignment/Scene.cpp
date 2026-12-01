#include "Scene.h"

// How deep each constant buffer ring is: the most meshes drawn with one shader
// in a frame, times the number of frames the GPU can be behind (slide 119 of
// the GPU Drawing lecture). Three meshes per frame, so this is plenty.
static const unsigned int MAX_DRAW_CALLS = 1024;

// The plane from slide 22 is 30 x 30 world units, which is huge next to a 2 unit
// cube. Scaling it through the world matrix gives a 10 x 10 floor: at the
// camera distance from slide 25 that fills most of the view and leaves room for
// the cube and the sphere to stand on it.
static const float PLANE_SCALE = 1.0f / 3.0f;

bool Scene::init(Core* core, ShaderManager& shaderManager)
{
	// The mesh shader has a vertex shader and a pixel shader in one file
	// (slides 17 - 20)
	meshVertexShader = shaderManager.get("meshVS", "MeshShader.txt", "VS", "vs_5_0");
	meshPixelShader = shaderManager.get("meshPS", "MeshShader.txt", "PS", "ps_5_0");

	if (meshVertexShader == nullptr || meshPixelShader == nullptr)
		return false;

	// Inspect the compiled shaders and build a constant buffer for each
	// cbuffer they declare
	if (!meshVertexShader->reflect(core, MAX_DRAW_CALLS, false, true))
		return false;
	if (!meshPixelShader->reflect(core, MAX_DRAW_CALLS, true))
		return false;

	std::vector<STATIC_VERTEX> vertices;
	std::vector<unsigned int> indices;

	// --- plane (slides 21 - 22) ----------------------------------------
	vertices.push_back(GeneralMesh::addVertex(Vec3(-15, 0, -15), Vec3(0, 1, 0), 0, 0));
	vertices.push_back(GeneralMesh::addVertex(Vec3(15, 0, -15), Vec3(0, 1, 0), 1, 0));
	vertices.push_back(GeneralMesh::addVertex(Vec3(-15, 0, 15), Vec3(0, 1, 0), 0, 1));
	vertices.push_back(GeneralMesh::addVertex(Vec3(15, 0, 15), Vec3(0, 1, 0), 1, 1));

	// two triangles: (2,1,0) and (1,2,3)
	indices = { 2, 1, 0, 1, 2, 3 };
	plane.init(core, vertices, indices);

	// --- cube (slides 27 - 31) -----------------------------------------
	vertices.clear();
	indices.clear();
	GeneralMesh::createCube(vertices, indices);
	cube.init(core, vertices, indices);

	// --- sphere (slides 34 - 37) ---------------------------------------
	vertices.clear();
	indices.clear();
	GeneralMesh::createSphere(vertices, indices, 20, 20, 1.0f);
	sphere.init(core, vertices, indices);

	// Every mesh uses the same shaders and the same vertex layout, so one
	// pipeline state covers all of them (slide 23)
	psos.createPSO(core, "Mesh", meshVertexShader->blob, meshPixelShader->blob, plane.inputLayoutDesc);

	return true;
}

void Scene::update(float dt, float width, float height)
{
	time += dt;

	// Camera orbiting the scene (slide 25)
	const Vec3 cameraPosition(11.0f * cosf(time), 5.0f, 11.0f * sinf(time));
	view = Matrix::LookAt(cameraPosition, Vec3(0, 1, 0), Vec3(0, 1, 0));

	projection = Matrix::Perspective(45.0f, width / height, 0.1f, 100.0f);

	// Column vector convention: A * B applies B first
	viewProjection = projection * view;

	// The plane is scaled down and sits at the origin, so its surface is y = 0
	planeWorld = Matrix::Scaling(PLANE_SCALE);

	// The cube is 2 units across, so it sits on the floor when its centre is
	// at y = 1. Translation * Rotation applies the rotation first, so the cube
	// spins around its own centre instead of around the origin.
	cubeWorld = Matrix::Translation(Vec3(-2.0f, 1.0f, 0.0f)) * Matrix::RotationY(time * 0.8f);

	// The sphere has radius 1, so it also sits on the floor at y = 1
	sphereWorld = Matrix::Translation(Vec3(2.0f, 1.0f, 0.0f));
}

void Scene::drawMesh(Core* core, GeneralMesh& mesh, const Matrix& world)
{
	// Every mesh gets its own constant buffer slot: update() writes the block
	// of the current draw call, apply() binds it and moves the ring on
	// (slide 39 of the Geometry lecture, slides 121 - 123 of the previous one)
	meshVertexShader->update("staticMeshBuffer", "W", &world);
	meshVertexShader->update("staticMeshBuffer", "VP", &viewProjection);
	meshVertexShader->apply(core);

	mesh.draw(core);
}

void Scene::draw(Core* core)
{
	// Viewport, scissor rect and root signature (slide 71)
	core->beginRenderPass();

	// Shaders and layout are the same for all three meshes
	psos.bind(core, "Mesh");

	drawMesh(core, plane, planeWorld);
	drawMesh(core, cube, cubeWorld);
	drawMesh(core, sphere, sphereWorld);
}
