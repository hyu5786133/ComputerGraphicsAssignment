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
#include "Terrain.h"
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

// A weapon that is rigidly attached to a character's hand.
//
// The first person weapon models include the arms, so the meshes that only use
// arm bones are dropped when the weapon is loaded for an enemy: what is left is
// the gun on its own. Every gun part is weighted to the same "Gun_Bone", so the
// whole weapon can be drawn in its bind pose and placed with a single matrix.
struct EnemyWeapon
{
	std::vector<GeneralMesh> meshes;
	std::vector<MeshMaterial> materials;

	// The weapon keeps its own skeleton and plays its idle clip, so the gun is
	// drawn in the same pose the first person view uses (its raw bind pose has the
	// arms out, which points the barrel the wrong way)
	Animation animation;
	AnimationController controller;

	// The weapon model's own right hand inverse bind matrix. It maps a point from
	// the model's space into its hand space, which is exactly the mapping needed
	// to put the gun into another character's hand.
	Matrix handSpace = Matrix::Identity();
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

	// A paused frame is still drawn, but the world stops updating and the
	// pause panel is added to the HUD
	void setPaused(bool paused) { pausedNow = paused; }

	void cycleShadowMode() { shadowMode = (shadowMode + 1) % 3; }

	// For the window title while the performance numbers are being taken
	const char* shadowModeName() const
	{
		return (shadowMode == 0) ? "shadows off" : (shadowMode == 1) ? "shadows" : "shadows+AO";
	}

	// For the window title
	float playerHealth() const { return health; }
	int aliveEnemies() const { return livingEnemies; }
	int characterCount() const { return (int)characters.size(); }
	int ammoInMagazine() const { return weaponLoaded ? weapon.ammo : 0; }
	int ammoInReserve() const { return weaponLoaded ? weapon.reserveAmmo : 0; }
	bool weaponReloading() const { return weaponLoaded ? weapon.reloading : false; }
	const Vec3& playerPosition() const { return player.getPosition(); }

	// Temporary: the enemy weapon grip values, shown in the window title while
	// they are being lined up
	std::string gripDebugString() const
	{
		char buffer[160];
		sprintf_s(buffer, "grip %.1f %.1f %.1f r %.0f %.0f %.0f s %.2f",
			gripTranslation.x, gripTranslation.y, gripTranslation.z,
			gripYawDegrees, gripPitchDegrees, gripRollDegrees, gripScale);
		return std::string(buffer);
	}

private:
	void drawMesh(Core* core, GeneralMesh& mesh, const Matrix& world, const MeshMaterial& material);

	bool loadModelGroup(Core* core, const std::string& filename,
		const std::vector<Matrix>& transforms, float collisionRadiusScale);

	// Loads an animated model file once; the characters share the result
	CharacterModel* loadCharacterModel(Core* core, const std::string& filename);

	// Loads the gun half of a first person weapon model, for the enemies
	bool loadEnemyWeapon(Core* core, const std::string& filename);

	bool keyPressed(Window& win, int key);

	void updateLighting(Core* core, Shader* pixelShader);

	void drawSky(Core* core);

	// One shadow map for the whole frame, fitted around the player
	void updateShadowMatrix();
	void drawShadowMap(Core* core);
	void drawCharacters(Core* core);
	void drawEnemyWeapons(Core* core);
	void drawWeapon(Core* core);
	void drawOverlay(Core* core);

	// Pushes characters apart so they do not stack up on one spot
	void separateCharacters();

	// Grip tweak for the weapon in an enemy's hand, adjustable at run time so it
	// can be lined up by eye
	Matrix gripMatrix() const;

	// Player shooting: a ray through the middle of the screen
	void updateShooting(Window& win, float dt);
	bool rayHitsBox(const AABB& box, float& distance) const;

	PSOManager psos;
	TextureManager textureManager;

	Texture flatNormalMap;		// 1x1 (128, 128, 255)
	Texture defaultAlbedo;		// 1x1 grey, used when a texture file is missing

	LevelDefinition level;

	// --- ground --------------------------------------------------------
	Terrain terrain;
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

	// the gun the enemies carry, and a block of identity bone matrices used to
	// draw it in its bind pose
	std::unique_ptr<EnemyWeapon> enemyWeapon;
	Matrix identityBones[256];

	// The grip tweak, in the weapon model's hand space. The weapon model is in
	// centimetre-ish units, so the translation is in those units. Adjustable with
	// the arrow keys at run time to line the gun up with the hand.
	Vec3 gripTranslation = Vec3(10.0f, 20.0f, 3.0f);
	Vec3 gripTranslationDefault = Vec3(0.0f, 0.0f, 0.0f);	// measured from the model
	float gripYawDegrees = 290.0f;
	float gripPitchDegrees = 0.0f;
	float gripRollDegrees = 90.0f;
	float gripScale = 2.15f;

	// --- first person weapon ------------------------------------------------
	Weapon weapon;
	bool weaponLoaded = false;
	Matrix cameraWorld;

	// HUD: crosshair, health, ammo and the damage flash
	Overlay overlay;
	Shader* overlayVertexShader = nullptr;
	Shader* overlayPixelShader = nullptr;
	float damageFlash = 0.0f;

	// 0 = no shadows, 1 = shadows, 2 = shadows + ambient occlusion. F1 cycles it,
	// which is how the three configurations are measured on one frozen frame.
	int shadowMode = 2;
	bool pausedNow = false;
	float hitFlash = 0.0f;		// crosshair hit marker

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

	// World space -> shadow map, refitted every frame around the player
	Matrix lightViewProjection;

	// Lighting, in the pixel shader's constant buffer
	Vec4 lightDirection;
	Vec4 lightColour;
	Vec4 lightCamera;
};