#include "Scene.h"

#include <algorithm>
#include <fstream>
#include <map>

#include "GEMLoader.h"


// How deep each constant buffer ring is: the most meshes drawn with one shader
// in a frame, times the number of frames the GPU can be behind (slide 119 of
// the GPU Drawing lecture).
static const unsigned int MAX_DRAW_CALLS = 1024;

// Must match the instance array in InstancedVertexShader.txt
static const unsigned int MAX_INSTANCES = 64;

// The sky cube is centred on the camera and drawn with depth off
static const float SKY_SIZE = 200.0f;

static const unsigned int ANIMATION_MAX_DRAW_CALLS = 64;

// Player and combat tuning
static const float SHOT_RANGE = 60.0f;
static const float PLAYER_MAX_HEALTH = 100.0f;
static const float RESPAWN_DELAY = 2.5f;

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
	if (!loadLevelFile("Level.txt", level))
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
	animatedVertexShader = shaderManager.get("animatedVS", "AnimatedVertexShader.txt", "VS", "vs_5_0");

	if (meshVertexShader == nullptr || meshPixelShader == nullptr
		|| instancedVertexShader == nullptr || skyVertexShader == nullptr
		|| skyPixelShader == nullptr || animatedVertexShader == nullptr)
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
	if (!animatedVertexShader->reflect(core, ANIMATION_MAX_DRAW_CALLS, false, true))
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

		// tile the texture every 5 world units (the sampler wraps)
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
			if (entry.second.size() > MAX_INSTANCES)
				entry.second.resize(MAX_INSTANCES);

			if (!loadModelGroup(core, entry.first, entry.second, collisionScale[entry.first]))
				return false;
		}
	}

	// --- characters ----------------------------------------------------------
	for (const LevelCharacter& placement : level.characters)
	{
		CharacterModel* model = loadCharacterModel(core, placement.model);

		if (model == nullptr)
			return false;

		auto character = std::make_unique<Character>();
		character->init(model, placement.position, placement.yawDegrees, placement.scale);
		character->modelHeight = model->height * placement.scale;

		characters.push_back(std::move(character));
	}

	// --- HUD shaders -----------------------------------------------------------
	overlayVertexShader = shaderManager.get("overlayVS", "OverlayShader.txt", "VS", "vs_5_0");
	overlayPixelShader = shaderManager.get("overlayPS", "OverlayShader.txt", "PS", "ps_5_0");

	if (overlayVertexShader == nullptr || overlayPixelShader == nullptr)
		return false;

	// the overlay shaders take their vertices in clip space and have no
	// constant buffers, so there is nothing to reflect
	if (!overlayVertexShader->reflect(core, MAX_DRAW_CALLS, false))
		return false;

	if (!overlayPixelShader->reflect(core, MAX_DRAW_CALLS, true))
		return false;


	if (!overlay.init(core))
		return false;


	// --- the first person weapon ----------------------------------------------

	weaponLoaded = weapon.init(core, textureManager, "Models/Carbine.gem", &flatNormalMap);

	if (!weaponLoaded)
		return false;

	// --- pipeline states -------------------------------------------------------
	psos.createPSO(core, "Mesh", meshVertexShader->blob, meshPixelShader->blob, plane.inputLayoutDesc);
	psos.createPSO(core, "Instanced", instancedVertexShader->blob, meshPixelShader->blob, plane.inputLayoutDesc);

	if (!characters.empty())
	{
		psos.createPSO(core, "Animated", animatedVertexShader->blob, meshPixelShader->blob,
			characters[0]->model->meshes[0].inputLayoutDesc);
	}

	// The weapon is skinned like a character. Depth testing stays on so the
	// weapon's own parts (magazine, sights, hands) sort correctly; the depth
	// buffer is cleared just before it is drawn (see drawWeapon) so it never
	// pokes through the level geometry.
	psos.createPSO(core, "Weapon", animatedVertexShader->blob, meshPixelShader->blob,
		weapon.meshes[0].inputLayoutDesc, true,
		weapon.mirrorX ? D3D12_CULL_MODE_FRONT : D3D12_CULL_MODE_BACK);

	// the HUD is drawn over everything, with alpha blending
	psos.createPSO(core, "Overlay", overlayVertexShader->blob, overlayPixelShader->blob,
		overlay.inputLayoutDesc, false, D3D12_CULL_MODE_NONE, true);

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
	health = PLAYER_MAX_HEALTH;
	player.init(level.playerStart, level.playerYawDegrees * PI / 180.0f);

	return true;
}

// Height of a clip when it is actually posed, and how far its feet are below
// the model origin. The vertices are skinned with the same maths the vertex
// shader uses, on a sample of the model so this stays fast.
static void measureClip(Animation& animation, const std::string& clip,
	const std::vector<ANIMATED_VERTEX>& vertices, float& height, float& minY)
{
	height = 0.0f;
	minY = 0.0f;

	if (animation.animations.find(clip) == animation.animations.end())
		return;

	AnimationInstance instance;
	instance.animation = &animation;
	instance.update(clip, 0.0f);

	float lo = 1e30f;
	float hi = -1e30f;

	const size_t step = 8;		// sample the mesh, this only needs a measurement

	for (size_t i = 0; i < vertices.size(); i += step)
	{
		const ANIMATED_VERTEX& v = vertices[i];
		const Vec3 position(v.pos.x, v.pos.y, v.pos.z);

		Vec3 skinned(0, 0, 0);

		for (int b = 0; b < 4; b++)
		{
			if (v.boneWeights[b] == 0.0f)
				continue;

			skinned = skinned + instance.matrices[v.bonesIDs[b]].mulPoint(position) * v.boneWeights[b];
		}

		lo = std::min(lo, skinned.y);
		hi = std::max(hi, skinned.y);
	}

	if (hi > lo)
	{
		height = hi - lo;
		minY = lo;
	}
}

CharacterModel* Scene::loadCharacterModel(Core* core, const std::string& filename)
{
	auto existing = characterModels.find(filename);

	if (existing != characterModels.end())
		return existing->second.get();

	std::ifstream test(filename, std::ios::binary);
	if (!test.good())
	{
		MessageBoxA(NULL, ("Could not open " + filename +
			"\n\nRun the program from the project folder.").c_str(),
			"Model not found", MB_OK | MB_ICONERROR);
		return nullptr;
	}

	GEMLoader::GEMModelLoader loader;
	std::vector<GEMLoader::GEMMesh> gemMeshes;
	GEMLoader::GEMAnimation gemAnimation;
	loader.load(filename, gemMeshes, gemAnimation);

	if (gemMeshes.empty() || gemAnimation.bones.empty())
		return nullptr;

	auto model = std::make_unique<CharacterModel>();

	float maxHeight = 0.0f;
	float minHeight = 1e30f;
	std::vector<ANIMATED_VERTEX> sampledVertices;

	for (size_t i = 0; i < gemMeshes.size(); i++)
	{
		std::vector<ANIMATED_VERTEX> vertices(gemMeshes[i].verticesAnimated.size());

		if (!vertices.empty())
		{
			memcpy(&vertices[0], &gemMeshes[i].verticesAnimated[0],
				vertices.size() * sizeof(ANIMATED_VERTEX));
		}

		for (const ANIMATED_VERTEX& v : vertices)
		{
			maxHeight = std::max(maxHeight, v.pos.y);
			minHeight = std::min(minHeight, v.pos.y);
		}

		sampledVertices.insert(sampledVertices.end(), vertices.begin(), vertices.end());

		model->meshes.resize(gemMeshes.size());
		model->meshes[i].init(core, vertices, gemMeshes[i].indices);
		model->materials.push_back(loadMaterial(core, textureManager, gemMeshes[i].material, &flatNormalMap));
	}

	model->height = (maxHeight > minHeight) ? (maxHeight - minHeight) : 180.0f;

	// skeleton
	for (size_t i = 0; i < gemAnimation.bones.size(); i++)
	{
		Bone bone;
		bone.name = gemAnimation.bones[i].name;
		memcpy(&bone.offset, &gemAnimation.bones[i].offset, 16 * sizeof(float));
		bone.parentIndex = gemAnimation.bones[i].parentIndex;
		model->animation.skeleton.bones.push_back(bone);
	}

	memcpy(&model->animation.skeleton.globalInverse, &gemAnimation.globalInverse, 16 * sizeof(float));

	// animation sequences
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

		model->animation.animations.insert({ gemSequence.name, sequence });
	}

	CharacterModel* result = model.get();

	// Measure every clip so broken ones can be skipped, and find how far the
	// idle pose sits below the model origin so the feet can be put on the floor
	for (auto& entry : model->animation.animations)
	{
		float height = 0.0f;
		float minY = 0.0f;

		measureClip(model->animation, entry.first, sampledVertices, height, minY);

		if (height > 0.0f)
			model->clipHeights[entry.first] = height;
	}

	{
		float height = 0.0f;
		float minY = 0.0f;

		const std::string idle = findClip(model->animation, { "idle", "Idle", "idle (2)" });

		if (!idle.empty())
		{
			measureClip(model->animation, idle, sampledVertices, height, minY);

			if (height > 0.0f)
				model->groundOffset = -minY;
		}
	}

	characterModels[filename] = std::move(model);

	return result;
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

	Vec3 modelMin(1e30f, 1e30f, 1e30f);
	Vec3 modelMax(-1e30f, -1e30f, -1e30f);

	// The collision box is the trunk, not the canopy: the horizontal extent of
	// the lowest slice of the model. Using the whole bounding box would put an
	// invisible wall out where the branches are.
	float trunkRadius = 0.0f;
	float modelHeight = 0.0f;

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

	modelHeight = modelMax.y - modelMin.y;

	// second pass: how wide is the model near the ground?
	for (size_t i = 0; i < gemMeshes.size(); i++)
	{
		for (const GEMLoader::GEMStaticVertex& v : gemMeshes[i].verticesStatic)
		{
			if (v.position.y > modelMin.y + modelHeight * 0.15f)
				continue;

			const float distance = sqrtf(v.position.x * v.position.x + v.position.z * v.position.z);
			trunkRadius = std::max(trunkRadius, distance);
		}
	}

	if (trunkRadius <= 0.0f)
		trunkRadius = (modelMax.x - modelMin.x + modelMax.z - modelMin.z) * 0.25f;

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

	group->transforms = transforms;

	// collision box for every instance: the trunk footprint, the full height
	for (const Matrix& world : transforms)
	{
		const Vec3 base = world.mulPoint(Vec3(0.0f, modelMin.y, 0.0f));
		const Vec3 top = world.mulPoint(Vec3(0.0f, modelMax.y, 0.0f));

		// the model is scaled and rotated, so the radius follows the transform
		const float radius = trunkRadius * collisionRadiusScale * (top.y - base.y) / modelHeight;

		collisionWorld.addBox(AABB::fromCentreAndHalfExtents(
			Vec3(base.x, (base.y + top.y) * 0.5f, base.z),
			Vec3(std::max(radius, 0.2f), (top.y - base.y) * 0.5f, std::max(radius, 0.2f))));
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
	view = player.viewMatrix();

	projection = Matrix::Perspective(45.0f, width / height, 0.1f, 400.0f);
	viewProjection = projection * view;

	lightCamera = Vec4(cameraPosition.x, cameraPosition.y, cameraPosition.z, level.ambient);

	// --- shooting ------------------------------------------------------------
	updateShooting(win, dt);

	// --- characters: chase, attack, die ---------------------------------------
	livingEnemies = 0;

	const bool playerAlive = (health > 0.0f);

	for (std::unique_ptr<Character>& character : characters)
	{
		const float damage = character->update(dt, cameraPosition, playerAlive);

		if (damage > 0.0f)
		{
			health -= damage;

			// flash the screen red, brighter for a bigger hit
			damageFlash = std::min(1.0f, damageFlash + 0.35f + damage * 0.02f);
		}

		if (character->isAlive())
			livingEnemies++;
	}

	// the flash fades out over about half a second
	damageFlash = std::max(0.0f, damageFlash - dt * 1.8f);

	health = std::max(health, 0.0f);

	// respawn after being knocked down, so the level can be played again
	if (health <= 0.0f)
	{
		respawnTimer += dt;

		if (respawnTimer > RESPAWN_DELAY)
		{
			health = PLAYER_MAX_HEALTH;
			respawnTimer = 0.0f;
			player.init(level.playerStart, level.playerYawDegrees * PI / 180.0f);
		}
	}
	else
	{
		respawnTimer = 0.0f;
	}
}

void Scene::updateShooting(Window& win, float dt)
{
	// The view matrix is a rotation plus a translation, so its inverse is the
	// camera's own transform: the transpose of its rotation, with the camera
	// position as the translation. (Building it directly avoids relying on the
	// general matrix inverse for the weapon.)
	cameraWorld.m[0] = view.m[0];  cameraWorld.m[1] = view.m[4];  cameraWorld.m[2] = view.m[8];   cameraWorld.m[3] = cameraPosition.x;
	cameraWorld.m[4] = view.m[1];  cameraWorld.m[5] = view.m[5];  cameraWorld.m[6] = view.m[9];   cameraWorld.m[7] = cameraPosition.y;
	cameraWorld.m[8] = view.m[2];  cameraWorld.m[9] = view.m[6];  cameraWorld.m[10] = view.m[10]; cameraWorld.m[11] = cameraPosition.z;
	cameraWorld.m[12] = 0.0f;      cameraWorld.m[13] = 0.0f;      cameraWorld.m[14] = 0.0f;       cameraWorld.m[15] = 1.0f;

	// the weapon animation keeps running whatever else is happening
	weapon.update(dt);

	// reload on R
	if (keyPressed(win, 'R'))
		weapon.reload();

	if (health <= 0.0f)
		return;

	const bool mouseDown = win.mouseButtons[0];
	mouseWasDown = mouseDown;

	// fire: the weapon's own cooldown limits the rate, so holding the button
	// keeps firing like an automatic
	if (!mouseDown || !weapon.fire())
		return;


	// shoot down the middle of the screen: the closest living character whose
	// box the ray goes through
	Character* hitCharacter = nullptr;
	float closest = SHOT_RANGE;

	for (std::unique_ptr<Character>& character : characters)
	{
		if (!character->isAlive())
			continue;

		float distance = 0.0f;

		if (rayHitsBox(character->bounds(), distance) && distance < closest)
		{
			closest = distance;
			hitCharacter = character.get();
		}
	}

	if (hitCharacter != nullptr)
		hitCharacter->kill();
}

// Ray against an axis aligned box (the slab test)
bool Scene::rayHitsBox(const AABB& box, float& distance) const
{
	const Vec3 origin = cameraPosition;
	const Vec3 direction = player.forward();

	float tMin = 0.0f;
	float tMax = SHOT_RANGE;

	for (int axis = 0; axis < 3; axis++)
	{
		const float o = (axis == 0) ? origin.x : (axis == 1) ? origin.y : origin.z;
		const float d = (axis == 0) ? direction.x : (axis == 1) ? direction.y : direction.z;
		const float lo = (axis == 0) ? box.min.x : (axis == 1) ? box.min.y : box.min.z;
		const float hi = (axis == 0) ? box.max.x : (axis == 1) ? box.max.y : box.max.z;

		if (fabsf(d) < 1e-6f)
		{
			// parallel to this slab: miss if the ray is outside it
			if (o < lo || o > hi)
				return false;

			continue;
		}

		float t1 = (lo - o) / d;
		float t2 = (hi - o) / d;

		if (t1 > t2)
		{
			const float temp = t1;
			t1 = t2;
			t2 = temp;
		}

		tMin = std::max(tMin, t1);
		tMax = std::min(tMax, t2);

		if (tMin > tMax)
			return false;
	}

	distance = tMin;
	return true;
}

bool Scene::keyPressed(Window& win, int key)
{
	return win.keyDown[key];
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

void Scene::drawCharacters(Core* core)
{
	if (characters.empty())
		return;

	psos.bind(core, "Animated");

	for (std::unique_ptr<Character>& character : characters)
	{
		if (character->model == nullptr)
			continue;

		const Matrix world = character->world();

		for (size_t i = 0; i < character->model->meshes.size(); i++)
		{
			animatedVertexShader->update("animatedMeshBuffer", "W", &world);
			animatedVertexShader->update("animatedMeshBuffer", "VP", &viewProjection);
			animatedVertexShader->update("animatedMeshBuffer", "bones", character->boneMatrices());
			animatedVertexShader->apply(core);

			const MeshMaterial& material = character->model->materials[i];

			meshPixelShader->bindTexture(core, 2, material.albedo == nullptr ? -1 : material.albedo->heapOffset);
			meshPixelShader->bindTexture(core, 3, material.normalMap == nullptr ? -1 : material.normalMap->heapOffset);

			character->model->meshes[i].draw(core);
		}
	}
}

void Scene::drawWeapon(Core* core)
{
	if (!weaponLoaded)
		return;

	// Clear the depth buffer so the weapon always draws over the level, but its
	// own parts still depth test against each other
	core->clearDepth();

	psos.bind(core, "Weapon");

	// The weapon lives in camera space: it is the camera's own transform with a
	// small offset, so it stays in the corner of the screen wherever the player
	// looks
	// The shipped first person model is authored mirrored, so it can be flipped
	// on X (weapon.mirrorX). A negative scale flips the triangle winding, which
	// is why the weapon pipeline state culls the front faces instead.
	const Vec3 weaponScale = weapon.mirrorX
		? Vec3(-weapon.scale, weapon.scale, weapon.scale)
		: Vec3(weapon.scale, weapon.scale, weapon.scale);

	const Matrix weaponWorld = cameraWorld
		* Matrix::Translation(weapon.offset)
		* Matrix::RotationY(weapon.yawDegrees * PI / 180.0f)
		* Matrix::Scaling(weaponScale);

	for (size_t i = 0; i < weapon.meshes.size(); i++)
	{
		animatedVertexShader->update("animatedMeshBuffer", "W", &weaponWorld);
		animatedVertexShader->update("animatedMeshBuffer", "VP", &viewProjection);
		animatedVertexShader->update("animatedMeshBuffer", "bones", weapon.boneMatrices());
		animatedVertexShader->apply(core);

		const MeshMaterial& material = weapon.materials[i];

		meshPixelShader->bindTexture(core, 2, material.albedo == nullptr ? -1 : material.albedo->heapOffset);
		meshPixelShader->bindTexture(core, 3, material.normalMap == nullptr ? -1 : material.normalMap->heapOffset);

		weapon.meshes[i].draw(core);
	}
}

void Scene::drawOverlay(Core* core)
{
	const float width = (float)core->width;
	const float height = (float)core->height;

	overlay.begin(width, height);

	const float centreX = width * 0.5f;
	const float centreY = height * 0.5f;

	// --- crosshair: four thin arms, no centre dot --------------------------
	{
		const float armLength = 12.0f;		// pixels
		const float armWidth = 3.0f;
		const float gap = 6.0f;
		const Vec4 colour(0.20f, 1.00f, 0.30f, 1.0f);

		// left, right, top, bottom
		overlay.addRect(centreX - gap - armLength, centreY - armWidth * 0.5f, armLength, armWidth, colour);
		overlay.addRect(centreX + gap, centreY - armWidth * 0.5f, armLength, armWidth, colour);
		overlay.addRect(centreX - armWidth * 0.5f, centreY - gap - armLength, armWidth, armLength, colour);
		overlay.addRect(centreX - armWidth * 0.5f, centreY + gap, armWidth, armLength, colour);
	}

	// --- damage flash: a red screen tint that fades out --------------------
	if (damageFlash > 0.001f)
	{
		overlay.addRect(0.0f, 0.0f, width, height, Vec4(0.75f, 0.02f, 0.02f, damageFlash * 0.45f));
	}

	// --- health bar, bottom left --------------------------------------------
	{
		const float barX = 28.0f;
		const float barY = height - 62.0f;
		const float barWidth = 260.0f;
		const float barHeight = 22.0f;

		const float fraction = std::max(0.0f, std::min(1.0f, health / PLAYER_MAX_HEALTH));

		// dark backing, then the bar itself, then a thin outline
		overlay.addRect(barX - 4.0f, barY - 4.0f, barWidth + 8.0f, barHeight + 8.0f,
			Vec4(0.0f, 0.0f, 0.0f, 0.55f));
		overlay.addRect(barX, barY, barWidth, barHeight, Vec4(0.15f, 0.15f, 0.15f, 0.75f));

		// the bar turns from green to red as the player loses health
		const Vec4 barColour(
			1.0f - fraction * 0.85f,
			0.25f + fraction * 0.65f,
			0.15f,
			0.95f);
		overlay.addRect(barX, barY, barWidth * fraction, barHeight, barColour);

		// health as a number, inside the bar
		const std::string healthText = "HP " + std::to_string((int)std::ceil(health));
		overlay.addText(barX + 8.0f, barY + 5.0f, 2.0f, healthText, Vec4(1.0f, 1.0f, 1.0f, 1.0f));
	}

	// --- ammo, bottom right ---------------------------------------------------
	{
		const float pixelSize = 2.5f;
		const std::string ammoText = std::to_string(weapon.ammo) + "/" + std::to_string(weapon.reserveAmmo);

		// right aligned
		const float textWidth = overlay.textWidth(ammoText, pixelSize);
		const float textX = width - 28.0f - textWidth;
		const float textY = height - 62.0f;

		const Vec4 labelColour(0.85f, 0.85f, 0.85f, 0.9f);
		overlay.addText(textX, textY, pixelSize, ammoText,
			weapon.ammo == 0 ? Vec4(1.0f, 0.35f, 0.25f, 1.0f) : Vec4(1.0f, 0.95f, 0.55f, 1.0f));

		if (weapon.reloading)
		{
			overlay.addText(textX - overlay.textWidth("RELOADING ", pixelSize), textY, pixelSize,
				"RELOADING ", Vec4(1.0f, 0.45f, 0.2f, 1.0f));
		}

		const std::string enemyText = "HOSTILES " + std::to_string(livingEnemies);
		overlay.addText(textX - overlay.textWidth(enemyText, pixelSize), textY + 22.0f, pixelSize,
			enemyText, labelColour);
	}

	// --- a small marker when the player is down --------------------------------
	if (health <= 0.0f)
	{
		const std::string downText = "YOU ARE DOWN - RESPAWNING";
		const float pixelSize = 3.0f;
		overlay.addText((width - overlay.textWidth(downText, pixelSize)) * 0.5f, height * 0.42f,
			pixelSize, downText, Vec4(1.0f, 0.2f, 0.15f, 1.0f));
	}

	psos.bind(core, "Overlay");
	overlay.draw(core);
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

	// --- instanced level geometry ------------------------------------------------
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

	// --- characters ------------------------------------------------------------------
	drawCharacters(core);

	// --- first person weapon and HUD, on top of everything ----------------------------
	drawWeapon(core);
	drawOverlay(core);
}