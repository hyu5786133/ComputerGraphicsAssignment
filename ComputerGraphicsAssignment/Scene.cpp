#include "Scene.h"

#include <fstream>

#include "GEMLoader.h"

// How deep each constant buffer ring is: the most meshes drawn with one shader
// in a frame, times the number of frames the GPU can be behind (slide 119 of
// the GPU Drawing lecture). Four meshes per frame, so this is plenty.
static const unsigned int MAX_DRAW_CALLS = 1024;

// The plane from slide 22 is 30 x 30 world units. Scaling it through the world
// matrix gives a 20 x 20 floor, which is in proportion with the tree below
// (the acacia model is about 600 units across, so it is scaled down to ~7).
static const float PLANE_SCALE = 20.0f / 30.0f;

// The model is authored in centimetres: about 605 x 530 x 646 units. 0.012
// brings it down to roughly 7 x 6.4 x 7.8 world units (slide 114 of the
// Geometry lecture).
static const float MODEL_SCALE = 0.012f;

// The T-rex is about 300 x 580 x 1295 units, so 0.008 makes it 2.4 x 4.6 x 10.4
// world units: it stands on the floor and fits on it lengthways.
static const float ANIMATED_MODEL_SCALE = 0.008f;

// The animated shader carries all 256 bone matrices (16KB), so its constant
// buffer ring only needs to be deep enough to cover the frames in flight
static const unsigned int ANIMATION_MAX_DRAW_CALLS = 64;

// GEMStaticVertex and STATIC_VERTEX both hold position, normal, tangent, u, v
// as plain floats, so they are the same 48 bytes and the model data can be
// memcpy'd straight into a vertex buffer (slide 113 of the Geometry lecture).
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

bool Scene::init(Core* core, ShaderManager& shaderManager)
{
	// The mesh shader has a vertex shader and a pixel shader in one file
	// (slides 17 - 20 of the Geometry lecture)
	meshVertexShader = shaderManager.get("meshVS", "MeshShader.txt", "VS", "vs_5_0");
	meshPixelShader = shaderManager.get("meshPS", "MeshShader.txt", "PS", "ps_5_0");

	if (meshVertexShader == nullptr || meshPixelShader == nullptr)
		return false;

	// Inspect the compiled shaders and build a constant buffer for each
	// cbuffer they declare, and remember which register the texture is on
	// (slides 106, 115 - 117)
	if (!meshVertexShader->reflect(core, MAX_DRAW_CALLS, false, true))
		return false;
	if (!meshPixelShader->reflect(core, MAX_DRAW_CALLS, true))
		return false;

	std::vector<STATIC_VERTEX> vertices;
	std::vector<unsigned int> indices;

	// --- plane (slides 21 - 22 of Geometry) ----------------------------
	vertices.push_back(GeneralMesh::addVertex(Vec3(-15, 0, -15), Vec3(0, 1, 0), 0, 0));
	vertices.push_back(GeneralMesh::addVertex(Vec3(15, 0, -15), Vec3(0, 1, 0), 1, 0));
	vertices.push_back(GeneralMesh::addVertex(Vec3(-15, 0, 15), Vec3(0, 1, 0), 0, 1));
	vertices.push_back(GeneralMesh::addVertex(Vec3(15, 0, 15), Vec3(0, 1, 0), 1, 1));

	// two triangles: (2,1,0) and (1,2,3)
	indices = { 2, 1, 0, 1, 2, 3 };
	plane.init(core, vertices, indices);

	// --- cube (slides 27 - 31 of Geometry) -----------------------------
	vertices.clear();
	indices.clear();
	GeneralMesh::createCube(vertices, indices);
	cube.init(core, vertices, indices);

	// --- sphere (slides 34 - 37 of Geometry) --------------------------
	vertices.clear();
	indices.clear();
	GeneralMesh::createSphere(vertices, indices, 20, 20, 1.0f);
	sphere.init(core, vertices, indices);

	// --- model (slides 112 - 114 of Geometry) -------------------------
	// A missing model file makes the loader print an error and quit, so check
	// for it here where a useful message can be shown instead
	const std::string modelFilename = "Models/acacia_003.gem";
	{
		std::ifstream test(modelFilename, std::ios::binary);
		if (!test.good())
		{
			MessageBoxA(NULL,
				"Could not open Models/acacia_003.gem\n\n"
				"Run the program from the project folder (Debug > Start Debugging "
				"in Visual Studio), because the models are loaded relative to the "
				"working directory.",
				"Model not found", MB_OK | MB_ICONERROR);
			return false;
		}
	}

	GEMLoader::GEMModelLoader loader;
	std::vector<GEMLoader::GEMMesh> gemMeshes;
	loader.load(modelFilename, gemMeshes);

	if (gemMeshes.empty())
		return false;

	modelMeshes.resize(gemMeshes.size());

	for (size_t i = 0; i < gemMeshes.size(); i++)
	{
		// the GEM vertices can be copied straight into our vertex type
		// because the two layouts are identical
		std::vector<STATIC_VERTEX> meshVertices(gemMeshes[i].verticesStatic.size());

		if (!meshVertices.empty())
		{
			memcpy(&meshVertices[0], &gemMeshes[i].verticesStatic[0],
				meshVertices.size() * sizeof(STATIC_VERTEX));
		}

		modelMeshes[i].init(core, meshVertices, gemMeshes[i].indices);
	}

	// --- textures (slides 98 - 105) ------------------------------------
	// The model says which texture it wants in its material (slide 110)
	modelTextures.resize(modelMeshes.size());

	for (size_t i = 0; i < modelMeshes.size(); i++)
	{
		const std::string albedoFilename = gemMeshes[i].material.find("albedo").getValue();

		modelTextures[i] = albedoFilename.empty()
			? nullptr
			: loadTexture(core, textureManager, albedoFilename);

		if (modelTextures[i] == nullptr)
			return false;
	}

	// The shapes we generate have no material of their own. The three maps that
	// came with the model are used instead, which also proves that several
	// textures can live in the heap at once and be picked per draw call.
	planeTexture = loadTexture(core, textureManager, "Models/Textures/Textures1_alb.png");
	cubeTexture = loadTexture(core, textureManager, "Models/Textures/Textures1_nh.png");
	sphereTexture = loadTexture(core, textureManager, "Models/Textures/Textures1_rmax.png");

	if (planeTexture == nullptr || cubeTexture == nullptr || sphereTexture == nullptr)
		return false;

	// =====================================================================
	// Animated model (Animation slides 58 - 63)
	// =====================================================================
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

	// slide 59: copy the animated vertices into a vertex buffer each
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
	}

	// slide 60: bones
	for (size_t i = 0; i < gemAnimation.bones.size(); i++)
	{
		Bone bone;
		bone.name = gemAnimation.bones[i].name;
		memcpy(&bone.offset, &gemAnimation.bones[i].offset, 16 * sizeof(float));
		bone.parentIndex = gemAnimation.bones[i].parentIndex;
		animatedAnimation.skeleton.bones.push_back(bone);
	}

	memcpy(&animatedAnimation.skeleton.globalInverse, &gemAnimation.globalInverse, 16 * sizeof(float));

	// slide 61: the animation sequences (this model has attack, death, Idle,
	// idle2, roar, Run and walk)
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

				// the GEM types are the same layout as ours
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
	// textures, from each mesh's material (slide 110 of Geometry)
	animatedTextures.resize(animatedMeshes.size());

	for (size_t i = 0; i < animatedMeshes.size(); i++)
	{
		const std::string albedoFilename = animatedGemMeshes[i].material.find("albedo").getValue();

		animatedTextures[i] = albedoFilename.empty()
			? nullptr
			: loadTexture(core, textureManager, albedoFilename);

		if (animatedTextures[i] == nullptr)
			return false;
	}

	// Every mesh uses the same shaders and the same vertex layout, so one
	// pipeline state covers all of them (slide 23 of Geometry)
	psos.createPSO(core, "Mesh", meshVertexShader->blob, meshPixelShader->blob, plane.inputLayoutDesc);

	// The animated mesh has a different vertex layout (bone ids and weights) and
	// its own vertex shader; the pixel shader is shared with the static mesh
	// (slide 62)
	psos.createPSO(core, "Animated", animatedVertexShader->blob, meshPixelShader->blob,
		animatedMeshes[0].inputLayoutDesc);

	return true;
}

void Scene::update(float dt, Window& win)
{
	const float width = (float)win.width;
	const float height = (float)win.height;

	time += dt;

	// Camera orbiting the scene (slide 25 of Geometry), framed so that the
	// tree, the cube and the sphere are all in shot
	const Vec3 cameraPosition(16.0f * cosf(time), 9.0f, 16.0f * sinf(time));
	view = Matrix::LookAt(cameraPosition, Vec3(0, 2.5f, 0), Vec3(0, 1, 0));

	projection = Matrix::Perspective(45.0f, width / height, 0.1f, 100.0f);

	// Column vector convention: A * B applies B first
	viewProjection = projection * view;

	// The plane is scaled down and sits at the origin, so its surface is y = 0
	planeWorld = Matrix::Scaling(PLANE_SCALE);

	// The cube is 2 units across, so it sits on the floor when its centre is
	// at y = 1. Translation * Rotation applies the rotation first, so the cube
	// spins around its own centre instead of around the origin.
	cubeWorld = Matrix::Translation(Vec3(7.0f, 1.0f, 1.0f)) * Matrix::RotationY(time * 0.8f);

	// The sphere has radius 1, so it also sits on the floor at y = 1
	sphereWorld = Matrix::Translation(Vec3(7.0f, 1.0f, 5.5f));

	// The model's own base is at y = 0, so it only needs scaling and moving
	modelWorld = Matrix::Translation(Vec3(-7.0f, 0.0f, -4.0f)) * Matrix::Scaling(MODEL_SCALE);

	// The T-rex stands in the middle of the floor. Scale * Translation would
	// move it in model space, so the translation goes on the left.
	animatedWorld = Matrix::Translation(Vec3(0.0f, 0.0f, 0.0f)) * Matrix::Scaling(ANIMATED_MODEL_SCALE);

	// Feed the player's input into the animation state machine, then advance it
	// (slides 68 and 80 - 86)
	updateAnimationInput(win, dt);

	animatedController.update(dt);
}

bool Scene::keyPressed(Window& win, int key)
{
	// keyDown[] latches presses for one frame, so a key tap that starts and
	// ends between two frames is still seen here
	return win.keyDown[key];
}

void Scene::updateAnimationInput(Window& win, float dt)
{
	// Speed parameter: W walks, shift + W runs, nothing means stand still. This
	// is what drives the Idle / Walk / Run transitions, exactly like a game
	// would drive them from the player's velocity.
	// (Windows reports shift as VK_LSHIFT / VK_RSHIFT, never as VK_SHIFT)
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

	// Back to idle after dying, so the demo can be replayed
	if (keyPressed(win, 'L'))
		animatedController.play("Idle", 0.25f);
}

void Scene::initAnimationController()
{
	animatedController.init(&animatedAnimation);

	// slides 55 and 86: the T-rex model comes with these clips
	animatedController.addState("Idle", "Idle");
	animatedController.addState("Walk", "walk");
	animatedController.addState("Run", "Run");
	animatedController.addState("Roar", "roar", false);		// one shot
	animatedController.addState("Attack", "attack", false);
	animatedController.addState("Death", "death", false);

	// movement states, driven by the speed parameter. Walk is added after Run
	// so that "speed > 2" is checked first.
	animatedController.addTransition("Idle", "Run", AnimationCondition::FloatGreater, "speed", 2.0f, 0.2f);
	animatedController.addTransition("Idle", "Walk", AnimationCondition::FloatGreater, "speed", 0.1f, 0.2f);
	animatedController.addTransition("Walk", "Run", AnimationCondition::FloatGreater, "speed", 2.0f, 0.2f);
	animatedController.addTransition("Walk", "Idle", AnimationCondition::FloatLess, "speed", 0.1f, 0.2f);
	animatedController.addTransition("Run", "Walk", AnimationCondition::FloatLess, "speed", 2.0f, 0.2f);
	animatedController.addTransition("Run", "Idle", AnimationCondition::FloatLess, "speed", 0.1f, 0.2f);

	// one off actions that can interrupt any state
	animatedController.addTransition("any", "Roar", AnimationCondition::Trigger, "roar", 0.0f, 0.2f);
	animatedController.addTransition("any", "Attack", AnimationCondition::Trigger, "attack", 0.0f, 0.15f);
	animatedController.addTransition("any", "Death", AnimationCondition::Trigger, "death", 0.0f, 0.2f);

	// and back to idle when they have played once
	animatedController.addTransition("Roar", "Idle", AnimationCondition::AnimationFinished, "", 0.0f, 0.25f);
	animatedController.addTransition("Attack", "Idle", AnimationCondition::AnimationFinished, "", 0.0f, 0.25f);
}

void Scene::drawMesh(Core* core, GeneralMesh& mesh, const Matrix& world, Texture* texture)
{
	// Every mesh gets its own constant buffer slot: update() writes the block
	// of the current draw call, apply() binds it and moves the ring on
	// (slide 39 of Geometry, slides 121 - 123 of GPU Drawing)
	meshVertexShader->update("staticMeshBuffer", "W", &world);
	meshVertexShader->update("staticMeshBuffer", "VP", &viewProjection);
	meshVertexShader->apply(core);

	// Point the descriptor table at this mesh's texture (slide 107)
	if (texture != nullptr)
	{
		meshPixelShader->updateTexturePS(core, "tex", texture->heapOffset);
	}

	mesh.draw(core);
}

void Scene::draw(Core* core)
{
	// Viewport, scissor rect, root signature and the SRV heap (slides 31, 71)
	core->beginRenderPass();

	// Shaders and layout are the same for every mesh
	psos.bind(core, "Mesh");

	drawMesh(core, plane, planeWorld, planeTexture);
	drawMesh(core, cube, cubeWorld, cubeTexture);
	drawMesh(core, sphere, sphereWorld, sphereTexture);

	// The model is drawn one mesh at a time (slide 114 of Geometry); the acacia
	// is a single mesh, but a model file can contain several
	for (size_t i = 0; i < modelMeshes.size(); i++)
	{
		drawMesh(core, modelMeshes[i], modelWorld, modelTextures[i]);
	}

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

		if (animatedTextures[i] != nullptr)
		{
			meshPixelShader->updateTexturePS(core, "tex", animatedTextures[i]->heapOffset);
		}

		animatedMeshes[i].draw(core);
	}
}



