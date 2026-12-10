#pragma once

#include <Windows.h>
#include <d3d12.h>
#include <map>
#include <string>
#include <vector>
#include <cstring>

#include "Core.h"
#include "Math.h"

// ---------------------------------------------------------------------------
// Skeletal animation (Animation slides 43 - 57)
//
// A model comes with a skeleton (a tree of bones, each with an offset matrix)
// and a set of animations. Each animation is a list of frames, and every frame
// holds a translation, rotation and scale for every bone.
//
// Per frame the engine interpolates between two frames, builds the world
// matrix of every bone, and sends the whole array to the vertex shader, which
// blends the bones that influence each vertex.
// ---------------------------------------------------------------------------

// Slide 43: a bone is a name, a matrix that takes it from bone space to model
// space, and the index of its parent
struct Bone
{
	std::string name;
	Matrix offset;
	int parentIndex;
};

struct Skeleton
{
	std::vector<Bone> bones;
	Matrix globalInverse;
};

// Frame holds values for each bone (Slide 49)
struct AnimationFrame
{
	std::vector<Vec3> positions;
	std::vector<Quaternion> rotations;
	std::vector<Vec3> scales;
};

class AnimationSequence
{
public:
	std::vector<AnimationFrame> frames;
	float ticksPerSecond = 1.0f;

	Vec3 interpolate(Vec3 p1, Vec3 p2, float t)
	{
		return ((p1 * (1.0f - t)) + (p2 * t));
	}

	Quaternion interpolate(Quaternion q1, Quaternion q2, float t)
	{
		return Quaternion::Slerp(q1, q2, t);
	}

	float duration()
	{
		if (ticksPerSecond <= 0.0f)
			return 0.0f;

		return ((float)frames.size() / ticksPerSecond);
	}

	// Find frame given time and return interpolation factor between
	// that frame and the next (Slide 51)
	void calcFrame(float t, int& frame, float& interpolationFact)
	{
		interpolationFact = t * ticksPerSecond;
		frame = (int)floorf(interpolationFact);
		interpolationFact = interpolationFact - (float)frame;

		// t can be a hair past the end of the animation, so clamp
		frame = std::min(frame, (int)frames.size() - 1);
		frame = std::max(frame, 0);
	}

	// Find next frame given current frame (Slide 51)
	int nextFrame(int frame)
	{
		return std::min(frame + 1, (int)frames.size() - 1);
	}

	// Slide 52: interpolate this bone's local transform and add its parent's
	// world matrix. Bones are stored parent first, so matrices[parentIndex] is
	// already the parent's world matrix for this frame.
	Matrix interpolateBoneToGlobal(Matrix* matrices, int baseFrame, float interpolationFact,
		Skeleton* skeleton, int boneIndex)
	{
		const int frame = baseFrame;
		const int next = nextFrame(baseFrame);

		Matrix scale = Matrix::Scaling(interpolate(frames[frame].scales[boneIndex],
			frames[next].scales[boneIndex], interpolationFact));

		Matrix rotation = interpolate(frames[frame].rotations[boneIndex],
			frames[next].rotations[boneIndex], interpolationFact).toMatrix();

		Matrix translation = Matrix::Translation(interpolate(frames[frame].positions[boneIndex],
			frames[next].positions[boneIndex], interpolationFact));

		Matrix local = translation * rotation * scale;

		if (skeleton->bones[boneIndex].parentIndex > -1)
		{
			Matrix global = matrices[skeleton->bones[boneIndex].parentIndex] * local;
			return global;
		}

		return local;
	}
};

class Animation
{
public:
	std::map<std::string, AnimationSequence> animations;
	Skeleton skeleton;

	int bonesSize()
	{
		return (int)skeleton.bones.size();
	}

	void calcFrame(std::string name, float t, int& frame, float& interpolationFact)
	{
		animations[name].calcFrame(t, frame, interpolationFact);
	}

	Matrix interpolateBoneToGlobal(std::string name, Matrix* matrices, int baseFrame, float
		interpolationFact, int boneIndex)
	{
		return animations[name].interpolateBoneToGlobal(matrices, baseFrame,
			interpolationFact, &skeleton, boneIndex);
	}

	// Calculate final transformation matrix for all bones (Slide 54):
	// world matrix * inverse bind pose (the offset), then the global inverse
	void calcFinalTransforms(Matrix* matrices)
	{
		for (int i = 0; i < bonesSize(); i++)
		{
			matrices[i] = matrices[i] * skeleton.bones[i].offset * skeleton.globalInverse;
		}
	}
};

// Animation Instance - holds an instance of animation data, so that multiple
// characters can play the same animation data independently (slide 55)
class AnimationInstance
{
public:
	Animation* animation = nullptr;
	std::string currentAnimation;
	float t = 0.0f;
	Matrix matrices[256];	// max number of bones - decrease to optimise

	void resetAnimationTime()
	{
		t = 0;
	}

	bool animationFinished()
	{
		if (animation == nullptr)
			return true;

		auto found = animation->animations.find(currentAnimation);

		if (found == animation->animations.end())
			return true;

		return t >= found->second.duration();
	}

	// loop = true restarts the clip when it reaches the end; loop = false holds
	// the last frame and leaves animationFinished() true, which is what a one
	// shot clip (roar, attack, death) needs
	void update(std::string name, float dt, bool loop = true)
	{
		if (animation == nullptr)
			return;

		if (name == currentAnimation)
		{
			t += dt;
		}
		else
		{
			currentAnimation = name;
			t = 0;
		}

		if (loop == true && animationFinished() == true)
		{
			resetAnimationTime();
		}

		int frame = 0;
		float interpolationFact = 0;
		animation->calcFrame(name, t, frame, interpolationFact);

		const int boneCount = animation->bonesSize();

		if (boneCount > 256)
			return;		// matrices[] is not big enough

		for (int i = 0; i < boneCount; i++)
		{
			matrices[i] = animation->interpolateBoneToGlobal(name, matrices, frame, interpolationFact, i);
		}

		animation->calcFinalTransforms(matrices);
	}
};
