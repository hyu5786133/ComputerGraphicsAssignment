#pragma once

#include <Windows.h>
#include <memory>
#include <string>
#include <vector>

#include "Animation.h"
#include "AnimationController.h"
#include "Collision.h"
#include "ConstantBuffer.h"
#include "Core.h"
#include "Level.h"
#include "Math.h"
#include "Mesh.h"
#include "Player.h"
#include "PSO.h"
#include "Shader.h"
#include "ShaderManager.h"
#include "Texture.h"
#include "TextureManager.h"
#include "Window.h"

// ---------------------------------------------------------------------------
// Scene
//
// Draws the level described by Level.txt: a textured floor, instanced trees and
// plants, an animated character, one directional light and a procedural sky,
// explored with a first person camera that collides with the objects in the
// level.
// ---------------------------------------------------------------------------

// A mesh is drawn with an albedo texture and a normal map. Materials that have
// no normal map point at a 1x1 flat one, so the shader can always sample
// something sensible.
struct MeshMaterial
{
	Texture* albedo = nullptr;
	Texture* normalMap = nullptr;
};

// One model file, loaded once and drawn N times with instancing
struct ModelGroup
{
	std::vector<GeneralMesh> meshes;
	std::vector<MeshMaterial> materials;
	std::vector<Matrix> transforms;		// one world matrix per instance
};

class Scene
{
public:
	bool init(Core* core, ShaderManager& shaderManager);

	void update(float dt, Window& win);

	void draw(Core* core);

	const std::string& animationState() const { return animatedController.currentStateName(); }
	float animationSpeedValue() const { return animationSpeed; }
	const Vec3& playerPosition() const { return player.getPosition(); }

private:
	void drawMesh(Core* core, GeneralMesh& mesh, const Matrix& world, const MeshMaterial& material);

	// Loads a model file once and draws it at every one of the transforms
	// (instancing), adding a collision box for each instance
	bool loadModelGroup(Core* core, const std::string& filename,
		const std::vector<Matrix>& transforms, float collisionRadiusScale);

	// Loads the animated character: meshes, skeleton, animations and controller
	bool loadCharacter(Core* core, ShaderManager& shaderManager, const LevelCharacter& placement);

	bool keyPressed(Window& win, int key);
	void updateAnimationInput(Window& win, float dt);
	void initAnimationController();

	void updateLighting(Core* core, Shader* pixelShader);

	void drawSky(Core* core);

	PSOManager psos;
	TextureManager textureManager;

	Texture flatNormalMap;		// 1x1 (128, 128, 255)

	LevelDefinition level;

	// --- floor ---------------------------------------------------------
	GeneralMesh plane;
	MeshMaterial planeMaterial;
	Matrix planeWorld;

	// --- sky ------------------------------------------------------------
	GeneralMesh skyCube;
	Shader* skyVertexShader = nullptr;
	Shader* skyPixelShader = nullptr;

	// --- instanced level geometry ---------------------------------------
	std::vector<std::unique_ptr<ModelGroup>> modelGroups;
	CollisionWorld collisionWorld;

	Shader* meshVertexShader = nullptr;
	Shader* meshPixelShader = nullptr;
	Shader* instancedVertexShader = nullptr;

	// --- animated character ----------------------------------------------
	std::vector<GeneralMesh> animatedMeshes;
	std::vector<MeshMaterial> animatedMaterials;
	Animation animatedAnimation;
	AnimationController animatedController;
	Shader* animatedVertexShader = nullptr;
	Matrix animatedWorld;
	float animationSpeed = 0.0f;

	// --- player -----------------------------------------------------------
	Player player;

	float time = 0.0f;

	Vec3 cameraPosition;
	Matrix view;
	Matrix projection;
	Matrix viewProjection;

	// Lighting, in the pixel shader's constant buffer
	Vec4 lightDirection;
	Vec4 lightColour;
	Vec4 lightCamera;
};
