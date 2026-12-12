#pragma once

#include <Windows.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "Animation.h"
#include "AnimationController.h"
#include "Character.h"
#include "Collision.h"
#include "ConstantBuffer.h"
#include "Core.h"
#include "Level.h"
#include "Math.h"
#include "Mesh.h"
#include "Overlay.h"
#include "Player.h"
#include "PSO.h"
#include "Shader.h"
#include "ShaderManager.h"
#include "Texture.h"
#include "TextureManager.h"
#include "Weapon.h"
#include "Window.h"

// ---------------------------------------------------------------------------
// Scene
//
// Draws the level described by Level.txt: a textured floor, instanced trees and
// plants, animated characters, one directional light and a procedural sky,
// explored with a first person camera that collides with the objects in the
// level.
//
// The characters chase the player and attack when they get close; the player
// shoots back with the left mouse button.
// ---------------------------------------------------------------------------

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

	// For the window title
	float playerHealth() const { return health; }
	int aliveEnemies() const { return livingEnemies; }
	int characterCount() const { return (int)characters.size(); }
	int ammoInMagazine() const { return weaponLoaded ? weapon.ammo : 0; }
	int ammoInReserve() const { return weaponLoaded ? weapon.reserveAmmo : 0; }
	bool weaponReloading() const { return weaponLoaded ? weapon.reloading : false; }
	const Vec3& playerPosition() const { return player.getPosition(); }

private:
	void drawMesh(Core* core, GeneralMesh& mesh, const Matrix& world, const MeshMaterial& material);

	bool loadModelGroup(Core* core, const std::string& filename,
		const std::vector<Matrix>& transforms, float collisionRadiusScale);

	// Loads an animated model file once; the characters share the result
	CharacterModel* loadCharacterModel(Core* core, const std::string& filename);

	bool keyPressed(Window& win, int key);

	void updateLighting(Core* core, Shader* pixelShader);

	void drawSky(Core* core);
	void drawCharacters(Core* core);
	void drawWeapon(Core* core);
	void drawOverlay(Core* core);

	// Player shooting: a ray through the middle of the screen
	void updateShooting(Window& win, float dt);
	bool rayHitsBox(const AABB& box, float& distance) const;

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
	Shader* animatedVertexShader = nullptr;

	// --- characters -------------------------------------------------------
	std::map<std::string, std::unique_ptr<CharacterModel>> characterModels;
	std::vector<std::unique_ptr<Character>> characters;

	// --- first person weapon ------------------------------------------------
	Weapon weapon;
	bool weaponLoaded = false;
	Matrix cameraWorld;

	// HUD: crosshair, health, ammo and the damage flash
	Overlay overlay;
	Shader* overlayVertexShader = nullptr;
	Shader* overlayPixelShader = nullptr;
	float damageFlash = 0.0f;

	// --- player -----------------------------------------------------------
	Player player;
	float health = 100.0f;
	float respawnTimer = 0.0f;
	int livingEnemies = 0;
	bool mouseWasDown = false;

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