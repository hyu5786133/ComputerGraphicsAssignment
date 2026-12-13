#pragma once

#include <Windows.h>

#include <string>
#include <vector>

#include "Animation.h"
#include "GEMLoader.h"
#include "TextureManager.h"
#include "AnimationController.h"
#include "Mesh.h"
#include "Texture.h"

// ---------------------------------------------------------------------------
// First person weapon
//
// The weapon models from the asset library include the arms, and come with
// their own skeleton and a set of clips (idle, fire, reload, ...). The weapon is
// drawn in camera space, so it stays in the corner of the screen no matter
// where the player looks, and it is drawn last with depth testing off so it
// never pokes through a tree.
//
// The animation controller drives three states: idle, fire and reload.
// ---------------------------------------------------------------------------
class Weapon
{
public:
	bool init(Core* core, TextureManager& textureManager, const std::string& filename,
		Texture* flatNormalMap, Texture* defaultAlbedo);

	void update(float dt);

	// Trigger the fire animation if the weapon is ready, returns true if a shot
	// actually left the barrel this frame
	bool fire();

	// Start a reload, does nothing if the magazine is already full
	void reload();

	Matrix* boneMatrices() { return controller.boneMatrices(); }

	std::vector<GeneralMesh> meshes;
	std::vector<MeshMaterial> materials;

	AnimationController controller;

	// Ammo
	int magazineSize = 30;
	int ammo = 30;
	int reserveAmmo = 120;
	bool reloading = false;

	// model units -> world units, and where the weapon sits relative to the eye
	// The model is about 92 units long, so this scale makes it roughly a metre
	// long in world units, sitting 20cm in front of the eye and a little to the
	// right of centre, like a normal first person view
	float scale = 0.013f;
	Vec3 offset = Vec3(0.15f, 0.0f, 0.20f);

	// The model is authored left handed, so I mirrored it. Flipping it on
	// X swaps which hand is on the grip, which is sometimes needed for models
	// exported from the other side.
	bool mirrorX = true;
	float yawDegrees = 0.0f;

private:
	Animation animation;
	std::string fireClip;
	std::string reloadClip;

	float fireCooldown = 0.0f;
	float reloadTimer = 0.0f;
	float reloadDuration = 2.0f;
	float fireInterval = 0.12f;
};

inline bool Weapon::init(Core* core, TextureManager& textureManager, const std::string& filename,
	Texture* flatNormalMap, Texture* defaultAlbedo)
{
	GEMLoader::GEMModelLoader loader;
	std::vector<GEMLoader::GEMMesh> gemMeshes;
	GEMLoader::GEMAnimation gemAnimation;
	loader.load(filename, gemMeshes, gemAnimation);

	if (gemMeshes.empty() || gemAnimation.bones.empty())
		return false;

	// meshes and materials
	for (size_t i = 0; i < gemMeshes.size(); i++)
	{
		std::vector<ANIMATED_VERTEX> vertices(gemMeshes[i].verticesAnimated.size());

		if (!vertices.empty())
		{
			memcpy(&vertices[0], &gemMeshes[i].verticesAnimated[0],
				vertices.size() * sizeof(ANIMATED_VERTEX));
		}

		meshes.resize(gemMeshes.size());
		meshes[i].init(core, vertices, gemMeshes[i].indices);

		const std::string albedo = gemMeshes[i].material.find("albedo").getValue();
		const std::string normal = gemMeshes[i].material.find("nh").getValue();

		MeshMaterial material;
		material.albedo = albedo.empty() ? defaultAlbedo : textureManager.get(core, albedo);
		material.normalMap = normal.empty() ? flatNormalMap : textureManager.get(core, normal);

		if (material.albedo == nullptr)
			material.albedo = defaultAlbedo;

		if (material.normalMap == nullptr)
			material.normalMap = flatNormalMap;

		materials.push_back(material);
	}

	// skeleton
	for (size_t i = 0; i < gemAnimation.bones.size(); i++)
	{
		Bone bone;
		bone.name = gemAnimation.bones[i].name;
		memcpy(&bone.offset, &gemAnimation.bones[i].offset, 16 * sizeof(float));
		bone.parentIndex = gemAnimation.bones[i].parentIndex;
		animation.skeleton.bones.push_back(bone);
	}

	memcpy(&animation.skeleton.globalInverse, &gemAnimation.globalInverse, 16 * sizeof(float));

	// clips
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
				Vec3 boneScale;
				Quaternion rotation;

				memcpy(&position, &gemFrame.positions[b], sizeof(Vec3));
				memcpy(&rotation, &gemFrame.rotations[b], sizeof(Quaternion));
				memcpy(&boneScale, &gemFrame.scales[b], sizeof(Vec3));

				frame.positions.push_back(position);
				frame.rotations.push_back(rotation);
				frame.scales.push_back(boneScale);
			}

			sequence.frames.push_back(frame);
		}

		animation.animations.insert({ gemSequence.name, sequence });
	}

	// controller: idle / fire / reload
	controller.init(&animation);

	const std::string idle = findClip(animation, { "04 idle", "idle" });
	fireClip = findClip(animation, { "08 fire", "09 alternate fire", "fire" });
	reloadClip = findClip(animation, { "17 reload", "18 empty reload", "reload" });

	if (!idle.empty())
		controller.addState("Idle", idle);

	if (!fireClip.empty())
	{
		controller.addState("Fire", fireClip, false);
		controller.addTransition("any", "Fire", AnimationCondition::Trigger, "fire", 0.0f, 0.06f);

		if (!idle.empty())
			controller.addTransition("Fire", "Idle", AnimationCondition::AnimationFinished, "", 0.0f, 0.1f);
	}

	if (!reloadClip.empty())
	{
		controller.addState("Reload", reloadClip, false);
		controller.addTransition("any", "Reload", AnimationCondition::Trigger, "reload", 0.0f, 0.1f);

		if (!idle.empty())
			controller.addTransition("Reload", "Idle", AnimationCondition::AnimationFinished, "", 0.0f, 0.15f);

		reloadDuration = animation.animations[reloadClip].duration();
	}

	return true;
}

inline void Weapon::update(float dt)
{
	if (fireCooldown > 0.0f)
		fireCooldown -= dt;

	if (reloading)
	{
		reloadTimer -= dt;

		if (reloadTimer <= 0.0f)
		{
			// top the magazine up from the reserve
			const int needed = magazineSize - ammo;
			const int taken = (reserveAmmo < needed) ? reserveAmmo : needed;

			ammo += taken;
			reserveAmmo -= taken;
			reloading = false;
		}
	}

	controller.update(dt);
}

inline bool Weapon::fire()
{
	if (reloading || fireCooldown > 0.0f || ammo <= 0)
		return false;

	ammo--;
	fireCooldown = fireInterval;
	controller.trigger("fire");

	// out of ammo: start a reload straight away, like most shooters do
	if (ammo == 0)
		reload();

	return true;
}

inline void Weapon::reload()
{
	if (reloading || ammo >= magazineSize || reserveAmmo <= 0)
		return;

	reloading = true;
	reloadTimer = reloadDuration;
	controller.trigger("reload");
}
