#include "Scene.h"

#include <algorithm>
#include <fstream>

#include "GEMLoader.h"

// Where the simple shapes sit in the level (also used for their collision boxes)
static const Vec3 CUBE_POSITION(-3.0f, 1.0f, 3.0f);
static const Vec3 SPHERE_POSITION(3.0f, 1.0f, 4.0f);
static const Vec3 TREX_POSITION(0.0f, 0.0f, 0.0f);

// How deep each constant buffer ring is: the most meshes drawn with one shader
// in a frame, times the number of frames the GPU can be behind (slide 119 of
// the GPU Drawing lecture).
static const unsigned int MAX_DRAW_CALLS = 1024;

// The plane from slide 22 is 30 x 30 world units, scaled to a 60 x 60 clearing
static const float PLANE_SCALE = 60.0f / 30.0f;

// The sky cube is centred on the camera and drawn with depth off, so its size
// only has to be big enough to cover the far plane
static const float SKY_SIZE = 200.0f;

// The T-rex is about 300 x 580 x 1295 units, so 0.008 makes it 2.4 x 4.6 x 10.4
// world units: it stands on the floor and fits on it lengthways.
static const float ANIMATED_MODEL_SCALE = 0.008f;

static const unsigned int ANIMATION_MAX_DRAW_CALLS = 64;

static_assert(sizeof(STATIC_VERTEX) == sizeof(GEMLoader::GEMStaticVertex),
	"STATIC_VERTEX must match the layout of GEMStaticVertex");

static Texture* loadTexture(Core* core, TextureManager& textureManager, const std::string& filename)
{
	Texture* texture = textureManager.get(core, filename);

	if (texture == nullptr)
	{
		MessageBoxA(NULL, ("Could not load the texture " + filename +
			"\n\nRun the program from the project folder so that Models/Textures can be found.").c_str(),
			"Texture not found", MB_OK | MB_ICONERROR);
	}

	return texture;
}

static MeshMaterial loadMaterial(Core* core, TextureManager& textureManager,
	GEMLoader::GEMMaterial& gemMaterial, Texture* flatNormalMap)
{
	MeshMaterial material;

	const std::string albedoFilename = gemMaterial.find("albedo").getValue();
	const std::string normalFilename = gemMaterial.find("nh").getValue();

	material.albedo = albedoFilename.empty()
		? nullptr
		: loadTexture(core, textureManager, albedoFilename);

	material.normalMap = normalFilename.empty()
		? flatNormalMap
		: loadTexture(core, textureManager, normalFilename);

	return material;
}

// A tiny deterministic "random" generator, so the forest layout is the same
// every run (a level that moves every time you start is very confusing)
class LayoutRandom
{
public:
	explicit LayoutRandom(unsigned int seed) : state(seed) {}

	float next()
	{
		state = state * 1664525u + 1013904223u;
		return (float)((state >> 8) & 0xFFFF) / 65535.0f;
	}

	float range(float low, float high)
	{
		return low + (high - low) * next();
	}

private:
	unsigned int state;
};

bool Scene::init(Core* core, ShaderManager& shaderManager)
{
	// --- shaders ---------------------------------------------------------
	meshVertexShader = shaderManager.get("meshVS", "MeshShader.txt", "VS", "vs_5_0");
	meshPixelShader = shaderManager.get("meshPS", "MeshShader.txt", "PS", "ps_5_0");
	instancedVertexShader = shaderManager.get("instancedVS", "InstancedVertexShader.txt", "VS", "vs_5_0");
	skyVertexShader = shaderManager.get("skyVS", "SkyShader.txt", "VS", "vs_5_0");
	skyPixelShader = shaderManager.get("skyPS", "SkyShader.txt", "PS", "ps_5_0");

	if (meshVertexShader == nullptr || meshPixelShader == nullptr
		|| instancedVertexShader == nullptr || skyVertexShader == nullptr || skyPixelShader == nullptr)
		return false;

	if (!meshVertexShader->reflect(core, MAX_DRAW_CALLS, false, true))
		return false;
	if (!meshPixelShader->reflect(core, MAX_DRAW_CALLS, true, true))
		return false;
	if (!instancedVertexShader->reflect(core, MAX_DRAW_CALLS, false, true))
		return false;
	if (!skyVertexShader->reflect(core, MAX_DRAW_CALLS, false, true))
		return false;
	if (!skyPixelShader->reflect(core, MAX_DRAW_CALLS, true, true))
		return false;

	// --- 1x1 flat normal map ---------------------------------------------
	{
		const unsigned char flatNormalPixels[4] = { 128, 128, 255, 255 };
		if (!flatNormalMap.createFromPixels(core, 1, 1, flatNormalPixels))
			return false;
	}

	// --- floor ------------------------------------------------------------
	{
		std::vector<STATIC_VERTEX> vertices;
		vertices.push_back(GeneralMesh::addVertex(Vec3(-15, 0, -15), Vec3(0, 1, 0), 0, 0));
		vertices.push_back(GeneralMesh::addVertex(Vec3(15, 0, -15), Vec3(0, 1, 0), 1, 0));
		vertices.push_back(GeneralMesh::addVertex(Vec3(-15, 0, 15), Vec3(0, 1, 0), 0, 1));
		vertices.push_back(GeneralMesh::addVertex(Vec3(15, 0, 15), Vec3(0, 1, 0), 1, 1));

		std::vector<unsigned int> indices = { 2, 1, 0, 1, 2, 3 };
		plane.init(core, vertices, indices);

		// the sky uses the same cube geometry as the light box below
		vertices.clear();
		indices.clear();
		GeneralMesh::createCube(vertices, indices);
		skyCube.init(core, vertices, indices);
	}

	planeMaterial.albedo = loadTexture(core, textureManager, "Models/Textures/bark08_ALB.png");
	planeMaterial.normalMap = loadTexture(core, textureManager, "Models/Textures/bark08_NH.png");

	planeWorld = Matrix::Scaling(PLANE_SCALE);

	// --- simple shapes ------------------------------------------------------
	{
		std::vector<STATIC_VERTEX> vertices;
		std::vector<unsigned int> indices;

		GeneralMesh::createCube(vertices, indices);
		cube.init(core, vertices, indices);

		vertices.clear();
		indices.clear();
		GeneralMesh::createSphere(vertices, indices, 20, 20, 1.0f);
		sphere.init(core, vertices, indices);
	}

	cubeMaterial.albedo = loadTexture(core, textureManager, "Models/Textures/bark09_ALB.png");
	cubeMaterial.normalMap = loadTexture(core, textureManager, "Models/Textures/bark09_NH.png");
	sphereMaterial.albedo = loadTexture(core, textureManager, "Models/Textures/plant05_ALB.png");
	sphereMaterial.normalMap = loadTexture(core, textureManager, "Models/Textures/plant05_NH.png");

	collisionWorld.addBox(AABB::fromCentreAndHalfExtents(CUBE_POSITION, Vec3(1.0f, 1.0f, 1.0f)));
	collisionWorld.addBox(AABB::fromCentreAndHalfExtents(SPHERE_POSITION, Vec3(1.0f, 1.0f, 1.0f)));

	// --- the forest, with instancing ---------------------------------------
	// Each tree model is loaded once and then placed many times: one draw call
	// per mesh draws every copy of that tree (Game Graphics slides 18 - 24).
	struct TreeType
	{
		const char* filename;
		unsigned int count;
		float scale;
		float radiusMin;
		float radiusMax;
	};

	const TreeType treeTypes[] = {
		{ "Models/oak.gem",   8, 0.014f, 10.0f, 26.0f },
		{ "Models/pine1.gem", 8, 0.014f, 10.0f, 28.0f },
		{ "Models/birch.gem", 6, 0.014f, 12.0f, 26.0f },
		{ "Models/bamboo.gem", 8, 0.018f,  5.0f, 14.0f },
	};

	LayoutRandom random(1234);

	for (const TreeType& treeType : treeTypes)
	{
		std::vector<Matrix> transforms;

		for (unsigned int i = 0; i < treeType.count; i++)
		{
			// spread the trees around the clearing, keeping a gap where the
			// player starts and where the T-rex is
			const float angle = random.range(0.0f, TWO_PI);
			const float radius = random.range(treeType.radiusMin, treeType.radiusMax);

			const Vec3 position(cosf(angle) * radius, 0.0f, sinf(angle) * radius);

			if (position.Length() < 8.0f)
				continue;		// keep the middle of the clearing free

			const float scale = treeType.scale * random.range(0.85f, 1.15f);
			const float rotation = random.range(0.0f, TWO_PI);

			transforms.push_back(Matrix::Translation(position)
				* Matrix::RotationY(rotation)
				* Matrix::Scaling(scale));
		}

		if (!loadModelGroup(core, treeType.filename, transforms, 0.3f))
			return false;
	}

	// a few stumps and plants close to the middle
	{
		std::vector<Matrix> stumps = {
			Matrix::Translation(Vec3(-4.0f, 0.0f, 6.0f)) * Matrix::Scaling(0.02f),
			Matrix::Translation(Vec3(6.0f, 0.0f, -4.0f)) * Matrix::RotationY(1.0f) * Matrix::Scaling(0.018f),
			Matrix::Translation(Vec3(-7.0f, 0.0f, -3.0f)) * Matrix::RotationY(2.0f) * Matrix::Scaling(0.02f),
		};

		if (!loadModelGroup(core, "Models/stump.gem", stumps, 1.0f))
			return false;
	}

	// --- animated model -----------------------------------------------------
	animatedVertexShader = shaderManager.get("animatedVS", "AnimatedVertexShader.txt", "VS", "vs_5_0");

	if (animatedVertexShader == nullptr)
		return false;

	if (!animatedVertexShader->reflect(core, ANIMATION_MAX_DRAW_CALLS, false, true))
		return false;

	const std::string animatedFilename = "Models/TRex.gem";
	{
		std::ifstream test(animatedFilename, std::ios::binary);
		if (!test.good())
		{
			MessageBoxA(NULL,
				"Could not open Models/TRex.gem\n\nRun the program from the project folder.",
				"Model not found", MB_OK | MB_ICONERROR);
			return false;
		}
	}

	GEMLoader::GEMModelLoader animatedLoader;
	std::vector<GEMLoader::GEMMesh> animatedGemMeshes;
	GEMLoader::GEMAnimation gemAnimation;
	animatedLoader.load(animatedFilename, animatedGemMeshes, gemAnimation);

	if (animatedGemMeshes.empty() || gemAnimation.bones.empty())
		return false;

	animatedMeshes.resize(animatedGemMeshes.size());

	for (size_t i = 0; i < animatedGemMeshes.size(); i++)
	{
		std::vector<ANIMATED_VERTEX> animatedVertices(animatedGemMeshes[i].verticesAnimated.size());

		if (!animatedVertices.empty())
		{
			memcpy(&animatedVertices[0], &animatedGemMeshes[i].verticesAnimated[0],
				animatedVertices.size() * sizeof(ANIMATED_VERTEX));
		}

		animatedMeshes[i].init(core, animatedVertices, animatedGemMeshes[i].indices);
		animatedMaterials.push_back(loadMaterial(core, textureManager,
			animatedGemMeshes[i].material, &flatNormalMap));
	}

	for (size_t i = 0; i < gemAnimation.bones.size(); i++)
	{
		Bone bone;
		bone.name = gemAnimation.bones[i].name;
		memcpy(&bone.offset, &gemAnimation.bones[i].offset, 16 * sizeof(float));
		bone.parentIndex = gemAnimation.bones[i].parentIndex;
		animatedAnimation.skeleton.bones.push_back(bone);
	}

	memcpy(&animatedAnimation.skeleton.globalInverse, &gemAnimation.globalInverse, 16 * sizeof(float));

	for (size_t i = 0; i < gemAnimation.animations.size(); i++)
	{
		const GEMLoader::GEMAnimationSequence& gemSequence = gemAnimation.animations[i];

		AnimationSequence sequence;
		sequence.ticksPerSecond = gemSequence.ticksPerSecond;

		for (size_t f = 0; f < gemSequence.frames.size(); f++)
		{
			const GEMLoader::GEMAnimationFrame& gemFrame = gemSequence.frames[f];

			AnimationFrame frame;

			for (size_t b = 0; b < gemFrame.positions.size(); b++)
			{
				Vec3 position;
				Vec3 scale;
				Quaternion rotation;

				memcpy(&position, &gemFrame.positions[b], sizeof(Vec3));
				memcpy(&rotation, &gemFrame.rotations[b], sizeof(Quaternion));
				memcpy(&scale, &gemFrame.scales[b], sizeof(Vec3));

				frame.positions.push_back(position);
				frame.rotations.push_back(rotation);
				frame.scales.push_back(scale);
			}

			sequence.frames.push_back(frame);
		}

		animatedAnimation.animations.insert({ gemSequence.name, sequence });
	}

	initAnimationController();

	// the T-rex blocks the player too
	collisionWorld.addBox(AABB::fromCentreAndHalfExtents(
		TREX_POSITION + Vec3(0.0f, 2.3f, 0.0f), Vec3(0.9f, 2.3f, 5.0f)));

	// --- pipeline states -----------------------------------------------------
	psos.createPSO(core, "Mesh", meshVertexShader->blob, meshPixelShader->blob, plane.inputLayoutDesc);
	psos.createPSO(core, "Instanced", instancedVertexShader->blob, meshPixelShader->blob, plane.inputLayoutDesc);
	psos.createPSO(core, "Animated", animatedVertexShader->blob, meshPixelShader->blob,
		animatedMeshes[0].inputLayoutDesc);
	// the sky is drawn first with depth off, so the level always draws over it
	psos.createPSO(core, "Sky", skyVertexShader->blob, skyPixelShader->blob, plane.inputLayoutDesc, false);

	// --- light ----------------------------------------------------------------
	lightDirection = Vec4(0.35f, 0.80f, 0.45f, 0.0f);
	lightColour = Vec4(1.0f, 0.96f, 0.88f, 1.0f);

	// --- player ----------------------------------------------------------------
	player.init(Vec3(0.0f, 0.0f, -12.0f), 0.0f);

	return true;
}

bool Scene::loadModelGroup(Core* core, const std::string& filename,
	const std::vector<Matrix>& transforms, float collisionRadiusScale)
{
	std::ifstream test(filename, std::ios::binary);
	if (!test.good())
	{
		MessageBoxA(NULL, ("Could not open " + filename +
			"\n\nRun the program from the project folder so that Models can be found.").c_str(),
			"Model not found", MB_OK | MB_ICONERROR);
		return false;
	}

	GEMLoader::GEMModelLoader loader;
	std::vector<GEMLoader::GEMMesh> gemMeshes;
	loader.load(filename, gemMeshes);

	if (gemMeshes.empty())
		return false;

	auto group = std::make_unique<ModelGroup>();

	// Bounding box of the model in its own space (used for collision)
	Vec3 modelMin(1e30f, 1e30f, 1e30f);
	Vec3 modelMax(-1e30f, -1e30f, -1e30f);

	for (size_t i = 0; i < gemMeshes.size(); i++)
	{
		std::vector<STATIC_VERTEX> meshVertices(gemMeshes[i].verticesStatic.size());

		if (!meshVertices.empty())
		{
			memcpy(&meshVertices[0], &gemMeshes[i].verticesStatic[0],
				meshVertices.size() * sizeof(STATIC_VERTEX));
		}

		for (const STATIC_VERTEX& v : meshVertices)
		{
			modelMin = Vec3(std::min(modelMin.x, v.pos.x), std::min(modelMin.y, v.pos.y), std::min(modelMin.z, v.pos.z));
			modelMax = Vec3(std::max(modelMax.x, v.pos.x), std::max(modelMax.y, v.pos.y), std::max(modelMax.z, v.pos.z));
		}

		group->materials.push_back(loadMaterial(core, textureManager, gemMeshes[i].material, &flatNormalMap));
	}

	group->meshes.resize(gemMeshes.size());

	for (size_t i = 0; i < gemMeshes.size(); i++)
	{
		std::vector<STATIC_VERTEX> meshVertices(gemMeshes[i].verticesStatic.size());

		if (!meshVertices.empty())
		{
			memcpy(&meshVertices[0], &gemMeshes[i].verticesStatic[0],
				meshVertices.size() * sizeof(STATIC_VERTEX));
		}

		group->meshes[i].init(core, meshVertices, gemMeshes[i].indices);
	}

	// the transforms are uploaded to the shader's constant buffer when drawn
	group->transforms = transforms;

	// collision box for every instance, shrunk towards the trunk
	const Vec3 corners[8] = {
		Vec3(modelMin.x, modelMin.y, modelMin.z), Vec3(modelMax.x, modelMin.y, modelMin.z),
		Vec3(modelMin.x, modelMax.y, modelMin.z), Vec3(modelMax.x, modelMax.y, modelMin.z),
		Vec3(modelMin.x, modelMin.y, modelMax.z), Vec3(modelMax.x, modelMin.y, modelMax.z),
		Vec3(modelMin.x, modelMax.y, modelMax.z), Vec3(modelMax.x, modelMax.y, modelMax.z),
	};

	for (const Matrix& world : transforms)
	{
		Vec3 worldMin(1e30f, 1e30f, 1e30f);
		Vec3 worldMax(-1e30f, -1e30f, -1e30f);

		for (const Vec3& corner : corners)
		{
			const Vec3 p = world.mulPoint(corner);
			worldMin = Vec3(std::min(worldMin.x, p.x), std::min(worldMin.y, p.y), std::min(worldMin.z, p.z));
			worldMax = Vec3(std::max(worldMax.x, p.x), std::max(worldMax.y, p.y), std::max(worldMax.z, p.z));
		}

		const Vec3 centre = (worldMin + worldMax) * 0.5f;
		const Vec3 size = worldMax - worldMin;

		collisionWorld.addBox(AABB::fromCentreAndHalfExtents(centre, Vec3(
			size.x * 0.5f * collisionRadiusScale,
			size.y * 0.5f,
			size.z * 0.5f * collisionRadiusScale)));
	}

	modelGroups.push_back(std::move(group));

	return true;
}

void Scene::update(float dt, Window& win)
{
	const float width = (float)win.width;
	const float height = (float)win.height;

	time += dt;

	// --- player -------------------------------------------------------------
	player.update(win, dt, collisionWorld);

	cameraPosition = player.eyePosition();
	lookDirection = player.forward();
	view = player.viewMatrix();

	projection = Matrix::Perspective(45.0f, width / height, 0.1f, 400.0f);

	viewProjection = projection * view;

	// --- world transforms -----------------------------------------------------
	cubeWorld = Matrix::Translation(CUBE_POSITION) * Matrix::RotationY(time * 0.8f);
	sphereWorld = Matrix::Translation(SPHERE_POSITION);
	animatedWorld = Matrix::Translation(TREX_POSITION) * Matrix::Scaling(ANIMATED_MODEL_SCALE);

	// --- light ------------------------------------------------------------------
	Vec3 lightDir(0.35f, 0.85f, 0.45f);
	const float lightLength = sqrtf(lightDir.x * lightDir.x + lightDir.y * lightDir.y + lightDir.z * lightDir.z);
	lightDirection = Vec4(lightDir.x / lightLength, lightDir.y / lightLength, lightDir.z / lightLength, 0.0f);

	lightCamera = Vec4(cameraPosition.x, cameraPosition.y, cameraPosition.z, 0.25f);

	// --- animation ----------------------------------------------------------------
	updateAnimationInput(win, dt);
	animatedController.update(dt);
}

void Scene::updateLighting(Core* core, Shader* pixelShader)
{
	if (pixelShader == nullptr)
		return;

	pixelShader->update("lightingBuffer", "lightDirection", &lightDirection);
	pixelShader->update("lightingBuffer", "lightColour", &lightColour);
	pixelShader->update("lightingBuffer", "cameraPosition", &lightCamera);
	pixelShader->apply(core);
}

bool Scene::keyPressed(Window& win, int key)
{
	return win.keyDown[key];
}

void Scene::updateAnimationInput(Window& win, float dt)
{
	const bool running = win.keys[VK_SHIFT] || win.keys[VK_LSHIFT] || win.keys[VK_RSHIFT];
	animationSpeed = win.keys['W'] ? (running ? 3.0f : 1.0f) : 0.0f;

	animatedController.setFloat("speed", animationSpeed);

	if (keyPressed(win, 'R'))
		animatedController.trigger("roar");

	if (keyPressed(win, 'F'))
		animatedController.trigger("attack");

	if (keyPressed(win, 'K'))
		animatedController.trigger("death");

	if (keyPressed(win, 'L'))
		animatedController.play("Idle", 0.25f);
}

void Scene::initAnimationController()
{
	animatedController.init(&animatedAnimation);

	animatedController.addState("Idle", "Idle");
	animatedController.addState("Walk", "walk");
	animatedController.addState("Run", "Run");
	animatedController.addState("Roar", "roar", false);
	animatedController.addState("Attack", "attack", false);
	animatedController.addState("Death", "death", false);

	animatedController.addTransition("Idle", "Run", AnimationCondition::FloatGreater, "speed", 2.0f, 0.2f);
	animatedController.addTransition("Idle", "Walk", AnimationCondition::FloatGreater, "speed", 0.1f, 0.2f);
	animatedController.addTransition("Walk", "Run", AnimationCondition::FloatGreater, "speed", 2.0f, 0.2f);
	animatedController.addTransition("Walk", "Idle", AnimationCondition::FloatLess, "speed", 0.1f, 0.2f);
	animatedController.addTransition("Run", "Walk", AnimationCondition::FloatLess, "speed", 2.0f, 0.2f);
	animatedController.addTransition("Run", "Idle", AnimationCondition::FloatLess, "speed", 0.1f, 0.2f);

	animatedController.addTransition("any", "Roar", AnimationCondition::Trigger, "roar", 0.0f, 0.2f);
	animatedController.addTransition("any", "Attack", AnimationCondition::Trigger, "attack", 0.0f, 0.15f);
	animatedController.addTransition("any", "Death", AnimationCondition::Trigger, "death", 0.0f, 0.2f);

	animatedController.addTransition("Roar", "Idle", AnimationCondition::AnimationFinished, "", 0.0f, 0.25f);
	animatedController.addTransition("Attack", "Idle", AnimationCondition::AnimationFinished, "", 0.0f, 0.25f);
}

void Scene::drawSky(Core* core)
{
	// The cube follows the camera, so it always surrounds the player
	const Matrix skyWorld = Matrix::Translation(cameraPosition) * Matrix::Scaling(SKY_SIZE);

	skyVertexShader->update("staticMeshBuffer", "W", &skyWorld);
	skyVertexShader->update("staticMeshBuffer", "VP", &viewProjection);
	skyVertexShader->apply(core);

	updateLighting(core, skyPixelShader);

	skyCube.draw(core);
}

void Scene::drawMesh(Core* core, GeneralMesh& mesh, const Matrix& world, const MeshMaterial& material)
{
	meshVertexShader->update("staticMeshBuffer", "W", &world);
	meshVertexShader->update("staticMeshBuffer", "VP", &viewProjection);
	meshVertexShader->apply(core);

	meshPixelShader->bindTexture(core, 2, material.albedo == nullptr ? -1 : material.albedo->heapOffset);
	meshPixelShader->bindTexture(core, 3, material.normalMap == nullptr ? -1 : material.normalMap->heapOffset);

	mesh.draw(core);
}

void Scene::draw(Core* core)
{
	core->beginRenderPass();

	// --- sky first, with depth off ------------------------------------------
	psos.bind(core, "Sky");
	drawSky(core);

	// --- the lit level ---------------------------------------------------------
	psos.bind(core, "Mesh");
	updateLighting(core, meshPixelShader);

	drawMesh(core, plane, planeWorld, planeMaterial);
	drawMesh(core, cube, cubeWorld, cubeMaterial);
	drawMesh(core, sphere, sphereWorld, sphereMaterial);

	// --- instanced trees (one draw call per mesh, all copies at once) ----------
	psos.bind(core, "Instanced");

	for (std::unique_ptr<ModelGroup>& group : modelGroups)
	{
		if (group->transforms.empty())
			continue;

		for (size_t i = 0; i < group->meshes.size(); i++)
		{
			// Per instance world matrices and VP travel in the instanced
			// shader's constant buffer, so one draw call covers every copy of
			// this mesh (Game Graphics slides 20 - 24)
			instancedVertexShader->update("staticMeshBuffer", "VP", &viewProjection);
			instancedVertexShader->update("staticMeshBuffer", "instances", &group->transforms[0]);
			instancedVertexShader->apply(core);

			meshPixelShader->bindTexture(core, 2,
				group->materials[i].albedo == nullptr ? -1 : group->materials[i].albedo->heapOffset);
			meshPixelShader->bindTexture(core, 3,
				group->materials[i].normalMap == nullptr ? -1 : group->materials[i].normalMap->heapOffset);

			group->meshes[i].drawInstanced(core, (unsigned int)group->transforms.size());
		}
	}

	// --- animated model ----------------------------------------------------------
	psos.bind(core, "Animated");

	for (size_t i = 0; i < animatedMeshes.size(); i++)
	{
		animatedVertexShader->update("animatedMeshBuffer", "W", &animatedWorld);
		animatedVertexShader->update("animatedMeshBuffer", "VP", &viewProjection);
		animatedVertexShader->update("animatedMeshBuffer", "bones", animatedController.boneMatrices());
		animatedVertexShader->apply(core);

		if (animatedMaterials[i].albedo != nullptr)
		{
			meshPixelShader->bindTexture(core, 2, animatedMaterials[i].albedo->heapOffset);
		}

		if (animatedMaterials[i].normalMap != nullptr)
		{
			meshPixelShader->bindTexture(core, 3, animatedMaterials[i].normalMap->heapOffset);
		}

		animatedMeshes[i].draw(core);
	}
}