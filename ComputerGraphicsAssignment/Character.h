#pragma once

#include <Windows.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "Animation.h"
#include "AnimationController.h"
#include "Collision.h"
#include "Math.h"
#include "Mesh.h"
#include "Texture.h"

// ---------------------------------------------------------------------------
// Characters (animated models) and their behaviour
//
// A CharacterModel is one model file loaded once (meshes, materials and the
// animation data). A Character is one instance of it in the level, with its own
// animation controller and a very small state machine:
//
//   idle  -> chase (walk / run towards the player) -> attack (in range)
//   any   -> death (when it runs out of health)
//
// The clip names differ between models ("Idle" for the T-rex, "idle" for the
// soldiers), so the controller is built from a list of candidates per state and
// whatever the model actually has is used.
// ---------------------------------------------------------------------------

struct MeshMaterial
{
	Texture* albedo = nullptr;
	Texture* normalMap = nullptr;
};

struct CharacterModel
{
	std::vector<GeneralMesh> meshes;
	std::vector<MeshMaterial> materials;
	Animation animation;
	float height = 1.8f;			// bind pose height, in model units

	// How tall each clip is when it is actually posed. A couple of the shipped
	// clips have broken data (the running animation stores zero bone
	// translations, which collapses the whole skeleton), so a clip is only used
	// if its posed height is close to the model's real height.
	std::map<std::string, float> clipHeights;

	// The idle pose does not have its feet at y = 0 (it sits about a metre
	// lower than the bind pose), so the model is lifted by this much, in model
	// units, when it is drawn
	float groundOffset = 0.0f;

	// Bone the character holds a weapon with (found by name, e.g.
	// "mixamorig:RightHand"); -1 when the model has no hand bone
	int rightHandBone = -1;
};

// Pick the first candidate clip that exists and is not broken
inline std::string findWorkingClip(const CharacterModel& model, const std::vector<std::string>& candidates)
{
	for (const std::string& candidate : candidates)
	{
		auto height = model.clipHeights.find(candidate);

		if (height == model.clipHeights.end())
			continue;

		// a working clip is roughly the height of the model; broken data
		// collapses to a small fraction of it
		const float ratio = (model.height > 0.0f) ? (height->second / model.height) : 0.0f;

		if (ratio > 0.5f && ratio < 1.6f)
			return candidate;
	}

	return "";
}

// Find the first clip in candidates that the model actually has
inline std::string findClip(const Animation& animation, const std::vector<std::string>& candidates)
{
	for (const std::string& candidate : candidates)
	{
		if (animation.animations.find(candidate) != animation.animations.end())
			return candidate;
	}

	return "";
}

class Character
{
public:
	void init(CharacterModel* _model, const Vec3& _position, float yawDegrees, float scale)
	{
		model = _model;
		position = _position;
		yaw = yawDegrees * PI / 180.0f;
		modelScale = scale;
		health = maxHealth;
		alive = true;
		attackTimer = 0.0f;

		buildController();
	}

	// Returns the damage done to the player this frame
	float update(float dt, const Vec3& playerPosition, bool playerAlive, const CollisionWorld& world)
	{
		if (model == nullptr)
			return 0.0f;

		float damage = 0.0f;

		const Vec3 toPlayer = playerPosition - position;
		const float distanceXZ = sqrtf(toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z);

		if (alive == false)
		{
			// hold the death pose and keep tipping over (see world())
			deathTime += dt;
			controller.setFloat("speed", 0.0f);
			controller.update(dt);
			return 0.0f;
		}

		if (attackTimer > 0.0f)
			attackTimer -= dt;

		if (playerAlive == false)
		{
			controller.setFloat("speed", 0.0f);
			controller.update(dt);
			return 0.0f;
		}

		// always face the player
		if (distanceXZ > 0.01f)
		{
			yaw = atan2f(toPlayer.x, toPlayer.z);
		}

		if (distanceXZ < attackRange)
		{
			// In range: stand still and shoot. The shot only happens if a tree is
			// not in the way, which is what makes hiding behind a trunk work.
			controller.setFloat("speed", 0.0f);

			const Vec3 muzzle = position + Vec3(0.0f, 1.4f, 0.0f);
			const bool canSeePlayer = !world.rayBlocked(muzzle, playerPosition);

			if (attackTimer <= 0.0f && canSeePlayer)
			{
				controller.trigger("attack");
				attackTimer = attackInterval;
				damage = attackDamage;
			}
		}
		else if (distanceXZ < chaseRange)
		{
			// walk towards the player until they are in shooting range
			controller.setFloat("speed", 1.0f);

			if (distanceXZ > attackRange * 0.9f)
			{
				const Vec3 direction = Vec3(toPlayer.x, 0.0f, toPlayer.z).normalize();
				position = position + direction * (moveSpeed * dt);
			}
		}
		else
		{
			controller.setFloat("speed", 0.0f);
		}

		controller.update(dt);

		return damage;
	}

	void kill()
	{
		if (alive == false)
			return;

		alive = false;
		controller.play(deathState, 0.15f);
	}

	bool isAlive() const { return alive; }

	// The box used for shooting at this character
	AABB bounds() const
	{
		const float halfHeight = modelHeight * 0.5f;
		const float halfWidth = modelHeight * 0.25f;

		return AABB::fromCentreAndHalfExtents(
			Vec3(position.x, position.y + halfHeight, position.z),
			Vec3(halfWidth, halfHeight, halfWidth));
	}

	Matrix world() const
	{
		// model->groundOffset puts the feet of the animated pose on the floor
		const float lift = (model != nullptr) ? model->groundOffset * modelScale : 0.0f;

		// The shipped death clips stagger but never actually fall over, so a dead
		// character is tipped forwards about its feet over about a second
		float fall = 0.0f;

		if (!alive && deathTime > 0.0f)
		{
			const float t = std::min(1.0f, deathTime / FALL_DURATION);
			const float smooth = t * t * (3.0f - 2.1f * t);		// smoothstep
			fall = smooth * PI * 0.5f;
		}

		// the lift is applied before the rotations, so the tip happens about the
		// feet rather than about the hips
		return Matrix::Translation(position)
			* Matrix::RotationY(yaw)
			* Matrix::RotationX(fall)
			* Matrix::Translation(Vec3(0.0f, lift, 0.0f))
			* Matrix::Scaling(modelScale);
	}

	Matrix* boneMatrices() { return controller.boneMatrices(); }

	// Posed transform of the right hand, in the model's own space. The matrices
	// the shader uses are skinning matrices (posed * inverse bind), so the hand's
	// real pose is that skinning matrix times the bind pose again.
	Matrix rightHandPose() const
	{
		if (model == nullptr || model->rightHandBone < 0)
			return Matrix::Identity();

		const Matrix& skinning = const_cast<AnimationController&>(controller).boneMatrices()[model->rightHandBone];
		const Matrix bindPose = model->animation.skeleton.bones[model->rightHandBone].offset.invert();

		return skinning * bindPose;
	}

	const std::string& stateName() const { return controller.currentStateName(); }

	CharacterModel* model = nullptr;
	AnimationController controller;
	Vec3 position = Vec3(0, 0, 0);
	float yaw = 0.0f;
	float modelScale = 0.01f;
	float modelHeight = 1.8f;

	float maxHealth = 100.0f;
	float health = 100.0f;
	bool alive = true;

	float attackRange = 12.0f;		// mid range shots, not melee
	float chaseRange = 18.0f;
	float moveSpeed = 3.0f;
	float attackDamage = 5.0f;
	float attackInterval = 2.2f;

	// how much room this character needs, so two of them do not stand inside
	// each other (world units, in the XZ plane)
	float separationRadius = 0.55f;
	float attackTimer = 0.0f;

	// the clip name picked from the model's own animation list
	std::string deathState;

	// The shipped death clips stagger but never actually fall over, so the body
	// is tipped backwards here instead (seconds since death, and the angle that
	// follows from it)
	float deathTime = 0.0f;
	static constexpr float FALL_DURATION = 1.1f;

private:
	void buildController()
	{
		if (model == nullptr)
			return;

		controller.init(&model->animation);

		// The soldiers that carry a rifle also have aiming variants of the idle and
		// run clips. Those are preferred, so the enemy holds the weapon up instead
		// of letting it hang at the hip; a model without them falls back to the
		// plain clips.
		const std::string idle = findWorkingClip(*model,
			{ "rifle aiming idle", "idle aiming", "idle", "Idle", "idle (2)" });
		const std::string walk = findWorkingClip(*model, { "walking", "walk forward", "walk", "Walk" });
		const std::string run = findWorkingClip(*model,
			{ "rifle run", "running", "run forward", "Run", "sprint forward" });
		const std::string attack = findWorkingClip(*model, { "firing rifle", "attack", "Attack", "08 fire" });
		deathState = findWorkingClip(*model, { "death from the front", "death from the front headshot",
			"death", "Death", "death from the back" });

		if (!idle.empty())
			controller.addState("Idle", idle);

		if (!run.empty())
			controller.addState("Chase", run);
		else if (!walk.empty())
			controller.addState("Chase", walk);

		if (!attack.empty())
			controller.addState("Attack", attack, false);

		if (!deathState.empty())
			controller.addState("Death", deathState, false);

		// the speed parameter picks between standing still and moving; the
		// speed values set in update() are 0.0 and 1.0
		if (controller.hasState("Idle") && controller.hasState("Chase"))
		{
			controller.addTransition("Idle", "Chase", AnimationCondition::FloatGreater, "speed", 0.5f, 0.2f);
			controller.addTransition("Chase", "Idle", AnimationCondition::FloatLess, "speed", 0.5f, 0.2f);
		}

		// attack and death can interrupt anything
		if (controller.hasState("Attack"))
			controller.addTransition("any", "Attack", AnimationCondition::Trigger, "attack", 0.0f, 0.15f);

		if (controller.hasState("Death"))
			controller.addTransition("any", "Death", AnimationCondition::Trigger, "death", 0.0f, 0.15f);

		// back to chase / idle once a swing has finished
		if (controller.hasState("Attack") && controller.hasState("Chase"))
			controller.addTransition("Attack", "Chase", AnimationCondition::AnimationFinished, "", 0.0f, 0.2f);
	}
};
