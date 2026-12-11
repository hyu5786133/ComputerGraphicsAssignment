#include "Scene.h"

#include <algorithm>
#include <fstream>
#include <map>

#include "GEMLoader.h"

// How deep each constant buffer ring is: the most meshes drawn with one shader
// in a frame, times the number of frames the GPU can be behind (slide 119 of
// the GPU Drawing lecture).
static const unsigned int MAX_DRAW_CALLS = 1024;

// The sky cube is centred on the camera and drawn with depth off, so its size
// only has to be big enough to cover the far plane
static const float SKY_SIZE = 200.0f;

static const unsigned int ANIMATION_MAX_DRAW_CALLS = 64;

// Must match the size of the instance array in InstancedVertexShader.txt.
// Instances of one model are drawn in a single call, so this is also the
// maximum number of copies of one model in the level.
static const unsigned int MAX_INSTANCES = 64;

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

bool Scene::init(Core* core, ShaderManager& shaderManager)
{
	// --- the level ---------------------------------------------------------
	const std::string levelFilename = "Level.txt";

	if (!loadLevelFile(levelFilename, level))
	{
		MessageBoxA(NULL,
			"Could not open Level.txt\n\nRun the program from the project folder "
			"(Debug > Start Debugging in Visual Studio), because the level and the "
			"models are loaded relative to the working directory.",
			"Level not found", MB_OK | MB_ICONERROR);
		return false;
	}

	// --- shaders -----------------------------------------------------------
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

	// --- 1x1 flat normal map ------------------------------------------------
	{
		const unsigned char flatNormalPixels[4] = { 128, 128, 255, 255 };
		if (!flatNormalMap.createFromPixels(core, 1, 1, flatNormalPixels))
			return false;
	}

	// --- floor --------------------------------------------------------------
	{
		const float half = level.floorHalfSize;

		// tile the texture every 5 world units instead of stretching one copy
		// over the whole floor (the sampler wraps, see Core::createRootSignature)
		const float tiles = half / 2.5f;

		std::vector<STATIC_VERTEX> vertices;
		vertices.push_back(GeneralMesh::addVertex(Vec3(-half, 0, -half), Vec3(0, 1, 0), 0, 0));
		vertices.push_back(GeneralMesh::addVertex(Vec3(half, 0, -half), Vec3(0, 1, 0), tiles, 0));
		vertices.push_back(GeneralMesh::addVertex(Vec3(-half, 0, half), Vec3(0, 1, 0), 0, tiles));
		vertices.push_back(GeneralMesh::addVertex(Vec3(half, 0, half), Vec3(0, 1, 0), tiles, tiles));

		std::vector<unsigned int> indices = { 2, 1, 0, 1, 2, 3 };
		plane.init(core, vertices, indices);

		planeWorld = Matrix::Scaling(1.0f);

		// the sky uses the same cube geometry
		vertices.clear();
		indices.clear();
		GeneralMesh::createCube(vertices, indices);
		skyCube.init(core, vertices, indices);
	}

	planeMaterial.albedo = loadTexture(core, textureManager, level.floorAlbedo);
	planeMaterial.normalMap = level.floorNormal.empty()
		? &flatNormalMap
		: loadTexture(core, textureManager, level.floorNormal);

	if (planeMaterial.albedo == nullptr)
		return false;

	// --- the level geometry, grouped by model so it can be instanced --------
	{
		// model file -> the transforms of every object using it
		std::map<std::string, std::vector<Matrix>> grouped;
		std::map<std::string, float> collisionScale;

		for (const LevelMesh& mesh : level.meshes)
		{
			const Matrix world = Matrix::Translation(mesh.position)
				* Matrix::RotationY(mesh.yawDegrees * PI / 180.0f)
				* Matrix::Scaling(mesh.scale);

			grouped[mesh.model].push_back(world);
			collisionScale[mesh.model] = mesh.collisionScale;
		}

		for (auto& entry : grouped)
		{
			// instancing holds 64 transforms per group
			if (entry.second.size() > 64)
				entry.second.resize(64);

			if (!loadModelGroup(core, entry.first, entry.second, collisionScale[entry.first]))
				return false;
		}
	}

	// --- the animated character ----------------------------------------------
	if (!level.characters.empty())
	{
		if (!loadCharacter(core, shaderManager, level.characters[0]))
			return false;
	}

	// --- pipeline states -------------------------------------------------------
	psos.createPSO(core, "Mesh", meshVertexShader->blob, meshPixelShader->blob, plane.inputLayoutDesc);
	psos.createPSO(core, "Instanced", instancedVertexShader->blob, meshPixelShader->blob, plane.inputLayoutDesc);

	if (animatedVertexShader != nullptr)
	{
		psos.createPSO(core, "Animated", animatedVertexShader->blob, meshPixelShader->blob,
			animatedMeshes[0].inputLayoutDesc);
	}

	// the sky is drawn first with depth off, so the level always draws over it
	psos.createPSO(core, "Sky", skyVertexShader->blob, skyPixelShader->blob, plane.inputLayoutDesc, false);

	// --- light ----------------------------------------------------------------
	lightDirection = Vec4(level.lightDirection.x, level.lightDirection.y, level.lightDirection.z, 0.0f);

	{
		const float length = sqrtf(lightDirection.x * lightDirection.x
			+ lightDirection.y * lightDirection.y + lightDirection.z * lightDirection.z);

		if (length > 0.0f)
		{
			lightDirection.x /= length;
			lightDirection.y /= length;
			lightDirection.z /= length;
		}
	}

	lightColour = Vec4(level.lightColour.x, level.lightColour.y, level.lightColour.z, level.lightIntensity);

	// --- player ------------------------------------------------------------------
	player.init(level.playerStart, level.playerYawDegrees * PI / 180.0f);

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

bool Scene::loadCharacter(Core* core, ShaderManager& shaderManager, const LevelCharacter& placement)
{
	animatedVertexShader = shaderManager.get("animatedVS", "AnimatedVertexShader.txt", "VS", "vs_5_0");

	if (animatedVertexShader == nullptr)
		return false;

	if (!animatedVertexShader->reflect(core, ANIMATION_MAX_DRAW_CALLS, false, true))
		return false;

	std::ifstream test(placement.model, std::ios::binary);
	if (!test.good())
	{
		MessageBoxA(NULL, ("Could not open " + placement.model +
			"\n\nRun the program from the project folder.").c_str(),
			"Model not found", MB_OK | MB_ICONERROR);
		return false;
	}

	GEMLoader::GEMModelLoader loader;
	std::vector<GEMLoader::GEMMesh> gemMeshes;
	GEMLoader::GEMAnimation gemAnimation;
	loader.load(placement.model, gemMeshes, gemAnimation);

	if (gemMeshes.empty() || gemAnimation.bones.empty())
		return false;

	animatedMeshes.resize(gemMeshes.size());

	for (size_t i = 0; i < gemMeshes.size(); i++)
	{
		std::vector<ANIMATED_VERTEX> vertices(gemMeshes[i].verticesAnimated.size());

		if (!vertices.empty())
		{
			memcpy(&vertices[0], &gemMeshes[i].verticesAnimated[0],
				vertices.size() * sizeof(ANIMATED_VERTEX));
		}

		animatedMeshes[i].init(core, vertices, gemMeshes[i].indices);
		animatedMaterials.push_back(loadMaterial(core, textureManager, gemMeshes[i].material, &flatNormalMap));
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

	animatedWorld = Matrix::Translation(placement.position)
		* Matrix::RotationY(placement.yawDegrees * PI / 180.0f)
		* Matrix::Scaling(placement.scale);

	// the character blocks the player: a box around its body
	collisionWorld.addBox(AABB::fromCentreAndHalfExtents(
		placement.position + Vec3(0.0f, 2.3f, 0.0f) * placement.scale * 100.0f,
		Vec3(0.9f, 2.3f, 5.0f) * placement.scale * 100.0f));

	return true;
}

void Scene::update(float dt, Window& win)
{
	const float width = (float)win.width;
	const float height = (float)win.height;

	time += dt;

	player.update(win, dt, collisionWorld);

	cameraPosition = player.eyePosition();
	view = player.viewMatrix();

	projection = Matrix::Perspective(45.0f, width / height, 0.1f, 400.0f);
	viewProjection = projection * view;

	// the ambient strength travels in w of the camera light vector
	lightCamera = Vec4(cameraPosition.x, cameraPosition.y, cameraPosition.z, level.ambient);

	updateAnimationInput(win, dt);

	if (animatedVertexShader != nullptr)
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

	// --- instanced level geometry (one draw call per mesh, all copies at once) --
	psos.bind(core, "Instanced");

	for (std::unique_ptr<ModelGroup>& group : modelGroups)
	{
		if (group->transforms.empty())
			continue;

		// The shader's instance array always holds MAX_INSTANCES matrices, and
		// the constant buffer update copies the whole array, so the upload has
		// to be that size even when the group is smaller (padding with identity
		// matrices, which are never read because the draw uses the real count).
		Matrix instanceUpload[MAX_INSTANCES];

		for (unsigned int i = 0; i < MAX_INSTANCES; i++)
		{
			instanceUpload[i] = (i < group->transforms.size()) ? group->transforms[i] : Matrix();
		}

		for (size_t i = 0; i < group->meshes.size(); i++)
		{
			// Per instance world matrices and VP travel in the instanced
			// shader's constant buffer, so one draw call covers every copy of
			// this mesh (Game Graphics slides 20 - 24)
			instancedVertexShader->update("staticMeshBuffer", "VP", &viewProjection);
			instancedVertexShader->update("staticMeshBuffer", "instances", instanceUpload);
			instancedVertexShader->apply(core);

			meshPixelShader->bindTexture(core, 2,
				group->materials[i].albedo == nullptr ? -1 : group->materials[i].albedo->heapOffset);
			meshPixelShader->bindTexture(core, 3,
				group->materials[i].normalMap == nullptr ? -1 : group->materials[i].normalMap->heapOffset);

			group->meshes[i].drawInstanced(core, (unsigned int)group->transforms.size());
		}
	}

	// --- animated character ------------------------------------------------------
	if (animatedVertexShader == nullptr)
		return;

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
