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

// The plane from slide 22 is 30 x 30 world units. Scaling it through the world
// matrix gives a 45 x 45 floor, which is a small forest clearing.
static const float PLANE_SCALE = 45.0f / 30.0f;

// The T-rex is about 300 x 580 x 1295 units, so 0.008 makes it 2.4 x 4.6 x 10.4
// world units: it stands on the floor and fits on it lengthways.
static const float ANIMATED_MODEL_SCALE = 0.008f;

// The animated shader carries all 256 bone matrices (16KB), so its constant
// buffer ring only needs to be deep enough to cover the frames in flight
static const unsigned int ANIMATION_MAX_DRAW_CALLS = 64;

// The trees are authored in centimetres (they are 2 - 10 metres tall), so
// 0.01 brings them into the same units as the player, who is 1.8 tall
static const float TREE_SCALE = 0.01f;

// GEMStaticVertex and STATIC_VERTEX both hold position, normal, tangent, u, v
// as plain floats, so they are the same 48 bytes and the model data can be
// memcpy'd straight into a vertex buffer (slide 113 of Geometry).
static_assert(sizeof(STATIC_VERTEX) == sizeof(GEMLoader::GEMStaticVertex),
	"STATIC_VERTEX must match the layout of GEMStaticVertex");

// Load a texture through the manager, complaining if the file is not there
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

// Build a material out of a GEM material description: "albedo" and "nh" hold
// the file names (slide 110 of Geometry). Anything missing falls back to the
// flat normal map.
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

bool Scene::init(Core* core, ShaderManager& shaderManager)
{
	// The mesh shader has a vertex shader and a pixel shader in one file
	// (slides 17 - 20 of Geometry)
	meshVertexShader = shaderManager.get("meshVS", "MeshShader.txt", "VS", "vs_5_0");
	meshPixelShader = shaderManager.get("meshPS", "MeshShader.txt", "PS", "ps_5_0");

	if (meshVertexShader == nullptr || meshPixelShader == nullptr)
		return false;

	// Inspect the compiled shaders and build a constant buffer for each
	// cbuffer they declare, and remember which register each texture is on
	// (slides 106, 115 - 117)
	if (!meshVertexShader->reflect(core, MAX_DRAW_CALLS, false, true))
		return false;
	if (!meshPixelShader->reflect(core, MAX_DRAW_CALLS, true, true))
		return false;

	// A 1x1 flat normal map, so every material can be sampled
	{
		const unsigned char flatNormalPixels[4] = { 128, 128, 255, 255 };
		if (!flatNormalMap.createFromPixels(core, 1, 1, flatNormalPixels))
			return false;
	}

	// --- floor (slides 21 - 22 of Geometry) ----------------------------
	{
		std::vector<STATIC_VERTEX> vertices;
		vertices.push_back(GeneralMesh::addVertex(Vec3(-15, 0, -15), Vec3(0, 1, 0), 0, 0));
		vertices.push_back(GeneralMesh::addVertex(Vec3(15, 0, -15), Vec3(0, 1, 0), 1, 0));
		vertices.push_back(GeneralMesh::addVertex(Vec3(-15, 0, 15), Vec3(0, 1, 0), 0, 1));
		vertices.push_back(GeneralMesh::addVertex(Vec3(15, 0, 15), Vec3(0, 1, 0), 1, 1));

		// two triangles: (2,1,0) and (1,2,3)
		std::vector<unsigned int> indices = { 2, 1, 0, 1, 2, 3 };
		plane.init(core, vertices, indices);
	}

	planeMaterial.albedo = loadTexture(core, textureManager, "Models/Textures/bark08_ALB.png");
	planeMaterial.normalMap = loadTexture(core, textureManager, "Models/Textures/bark08_NH.png");

	if (planeMaterial.albedo == nullptr)
		return false;

	// --- simple obstacles ----------------------------------------------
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

	// --- the forest ----------------------------------------------------
	// Trees, stumps and plants, each placed with its own transform. Their
	// trunks are what the player collides with.
	struct TreePlacement
	{
		const char* filename;
		Vec3 position;
		float scale;
		float rotation;
	};

	const TreePlacement treePlacements[] = {
		{ "Models/oak.gem",       Vec3(-9.0f, 0.0f,  2.0f), 0.014f,  0.4f },
		{ "Models/pine1.gem",     Vec3( 8.0f, 0.0f, -6.0f), 0.014f,  1.1f },
		{ "Models/birch.gem",     Vec3(-6.0f, 0.0f, 10.0f), 0.014f, -0.7f },
		{ "Models/bamboo.gem",    Vec3( 4.0f, 0.0f,  8.0f), 0.018f,  2.0f },
		{ "Models/curlypalm.gem", Vec3(11.0f, 0.0f,  4.0f), 0.020f, -1.2f },
		{ "Models/stump.gem",     Vec3(-4.0f, 0.0f,  6.0f), 0.020f,  0.9f },
		{ "Models/banana1.gem",   Vec3( 9.0f, 0.0f, -2.0f), 0.020f,  0.2f },
		{ "Models/juniper.gem",   Vec3(-12.0f, 0.0f, -6.0f), 0.014f,  1.6f },
	};

	for (const TreePlacement& placement : treePlacements)
	{
		const Matrix world = Matrix::Translation(placement.position)
			* Matrix::RotationY(placement.rotation)
			* Matrix::Scaling(placement.scale);

		if (!loadModel(core, placement.filename, world, 0.25f))
			return false;
	}

	// --- animated model (Animation slides 58 - 68) ---------------------
	animatedVertexShader = shaderManager.get("animatedVS", "AnimatedVertexShader.txt", "VS", "vs_5_0");

	if (animatedVertexShader == nullptr)
		return false;

	// The bones are in the vertex shader's constant buffer (slide 67)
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

	// the state machine in front of the animation data (slides 80 - 86)
	initAnimationController();

	// --- pipeline states ------------------------------------------------
	psos.createPSO(core, "Mesh", meshVertexShader->blob, meshPixelShader->blob, plane.inputLayoutDesc);

	// The animated mesh has a different vertex layout (bone ids and weights) and
	// its own vertex shader; the pixel shader is shared with the static mesh
	psos.createPSO(core, "Animated", animatedVertexShader->blob, meshPixelShader->blob,
		animatedMeshes[0].inputLayoutDesc);

	// --- light ----------------------------------------------------------
	lightDirection = Vec4(0.35f, 0.80f, 0.45f, 0.0f);
	lightColour = Vec4(1.0f, 0.96f, 0.88f, 1.0f);		// slightly warm white

	// --- player ---------------------------------------------------------
	player.init(Vec3(0.0f, 0.0f, -12.0f), 0.0f);

	// --- collision boxes for the fixed obstacles -------------------------
	collisionWorld.addBox(AABB::fromCentreAndHalfExtents(CUBE_POSITION, Vec3(1.0f, 1.0f, 1.0f)));
	collisionWorld.addBox(AABB::fromCentreAndHalfExtents(SPHERE_POSITION, Vec3(1.0f, 1.0f, 1.0f)));

	// the T-rex is long, so its box follows its body (and is a little narrower
	// than the visual model so the tail does not block the level)
	collisionWorld.addBox(AABB::fromCentreAndHalfExtents(
		TREX_POSITION + Vec3(0.0f, 2.3f, 0.0f), Vec3(0.9f, 2.3f, 5.0f)));

	return true;
}

bool Scene::loadModel(Core* core, const std::string& filename, const Matrix& world,
	float collisionRadiusScale)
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

	ModelInstance instance;
	instance.world = world;

	// Bounding box of the whole model, in the model's own space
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

		instance.materials.push_back(loadMaterial(core, textureManager, gemMeshes[i].material, &flatNormalMap));
	}

	instance.meshes.resize(gemMeshes.size());

	for (size_t i = 0; i < gemMeshes.size(); i++)
	{
		std::vector<STATIC_VERTEX> meshVertices(gemMeshes[i].verticesStatic.size());

		if (!meshVertices.empty())
		{
			memcpy(&meshVertices[0], &gemMeshes[i].verticesStatic[0],
				meshVertices.size() * sizeof(STATIC_VERTEX));
		}

		instance.meshes[i].init(core, meshVertices, gemMeshes[i].indices);
	}

	// Transform the model bounds into world space and add a collision box.
	// The box is shrunk towards the trunk (collisionRadiusScale), so the player
	// can walk under the canopy but not through the tree.
	{
		const Vec3 corners[8] = {
			Vec3(modelMin.x, modelMin.y, modelMin.z), Vec3(modelMax.x, modelMin.y, modelMin.z),
			Vec3(modelMin.x, modelMax.y, modelMin.z), Vec3(modelMax.x, modelMax.y, modelMin.z),
			Vec3(modelMin.x, modelMin.y, modelMax.z), Vec3(modelMax.x, modelMin.y, modelMax.z),
			Vec3(modelMin.x, modelMax.y, modelMax.z), Vec3(modelMax.x, modelMax.y, modelMax.z),
		};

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
		const Vec3 halfExtents(
			size.x * 0.5f * collisionRadiusScale,
			size.y * 0.5f,
			size.z * 0.5f * collisionRadiusScale);

		collisionWorld.addBox(AABB::fromCentreAndHalfExtents(centre, halfExtents));
	}

	models.push_back(std::move(instance));

	return true;
}

void Scene::update(float dt, Window& win)
{
	const float width = (float)win.width;
	const float height = (float)win.height;

	time += dt;

	// --- player ---------------------------------------------------------
	player.update(win, dt, collisionWorld);

	cameraPosition = player.eyePosition();
	view = player.viewMatrix();

	projection = Matrix::Perspective(45.0f, width / height, 0.1f, 200.0f);

	// Column vector convention: A * B applies B first
	viewProjection = projection * view;

	// --- world transforms -----------------------------------------------
	planeWorld = Matrix::Scaling(PLANE_SCALE);

	cubeWorld = Matrix::Translation(CUBE_POSITION) * Matrix::RotationY(time * 0.8f);
	sphereWorld = Matrix::Translation(SPHERE_POSITION);

	// The T-rex stands in the middle of the clearing
	animatedWorld = Matrix::Translation(TREX_POSITION) * Matrix::Scaling(ANIMATED_MODEL_SCALE);

	// --- light ------------------------------------------------------------
	Vec3 lightDir(0.35f, 0.85f, 0.45f);
	const float lightLength = sqrtf(lightDir.x * lightDir.x + lightDir.y * lightDir.y + lightDir.z * lightDir.z);
	lightDirection = Vec4(lightDir.x / lightLength, lightDir.y / lightLength, lightDir.z / lightLength, 0.0f);

	// w carries the ambient strength
	lightCamera = Vec4(cameraPosition.x, cameraPosition.y, cameraPosition.z, 0.25f);

	// --- animation --------------------------------------------------------
	updateAnimationInput(win, dt);

	animatedController.update(dt);
}

void Scene::updateLighting(Core* core)
{
	// The pixel shader's own constant buffer (root parameter 1)
	meshPixelShader->update("lightingBuffer", "lightDirection", &lightDirection);
	meshPixelShader->update("lightingBuffer", "lightColour", &lightColour);
	meshPixelShader->update("lightingBuffer", "cameraPosition", &lightCamera);
	meshPixelShader->apply(core);
}

bool Scene::keyPressed(Window& win, int key)
{
	// keyDown[] latches presses for one frame, so a key tap that starts and
	// ends between two frames is still seen here
	return win.keyDown[key];
}

void Scene::updateAnimationInput(Window& win, float dt)
{
	// The T-rex walks or runs with the player's speed, so pressing W makes the
	// player move and the dinosaur run.
	const bool running = win.keys[VK_SHIFT] || win.keys[VK_LSHIFT] || win.keys[VK_RSHIFT];
	animationSpeed = win.keys['W'] ? (running ? 3.0f : 1.0f) : 0.0f;

	animatedController.setFloat("speed", animationSpeed);

	// One off actions, on the frame the key goes down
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

void Scene::drawMesh(Core* core, GeneralMesh& mesh, const Matrix& world, const MeshMaterial& material)
{
	// Every mesh gets its own constant buffer slot: update() writes the block
	// of the current draw call, apply() binds it and moves the ring on
	// (slide 39 of Geometry, slides 121 - 123 of GPU Drawing)
	meshVertexShader->update("staticMeshBuffer", "W", &world);
	meshVertexShader->update("staticMeshBuffer", "VP", &viewProjection);
	meshVertexShader->apply(core);

	// Material textures: albedo in table 2 (t0), normal map in table 3 (t1)
	meshPixelShader->bindTexture(core, 2, material.albedo == nullptr ? -1 : material.albedo->heapOffset);
	meshPixelShader->bindTexture(core, 3, material.normalMap == nullptr ? -1 : material.normalMap->heapOffset);

	mesh.draw(core);
}

void Scene::draw(Core* core)
{
	// Viewport, scissor rect, root signature and the SRV heap (slides 31, 71)
	core->beginRenderPass();

	// Lighting for every mesh this frame (one slot in the ring buffer)
	updateLighting(core);

	psos.bind(core, "Mesh");

	drawMesh(core, plane, planeWorld, planeMaterial);

	// the level: trees, stumps and plants
	for (ModelInstance& model : models)
	{
		for (size_t i = 0; i < model.meshes.size(); i++)
		{
			drawMesh(core, model.meshes[i], model.world, model.materials[i]);
		}
	}

	drawMesh(core, cube, cubeWorld, cubeMaterial);
	drawMesh(core, sphere, sphereWorld, sphereMaterial);

	// --- animated model (Animation slide 68) ---------------------------
	psos.bind(core, "Animated");

	for (size_t i = 0; i < animatedMeshes.size(); i++)
	{
		animatedVertexShader->update("animatedMeshBuffer", "W", &animatedWorld);
		animatedVertexShader->update("animatedMeshBuffer", "VP", &viewProjection);

		// the 256 bone matrices produced by the animation controller, which
		// blends the outgoing and incoming pose while a transition is blending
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
