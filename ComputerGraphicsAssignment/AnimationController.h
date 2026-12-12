#pragma once

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "Animation.h"

// ---------------------------------------------------------------------------
// AnimationController (slides 80 - 86)
//
// A small state machine in front of the animation data:
//
//   - each state plays one animation clip (looping or once)
//   - transitions between states are guarded by a condition: the clip
//     finished, a named trigger was fired, or a named float parameter passed
//     a threshold
//   - switching states cross fades between the old pose and the new one, so
//     the character does not pop (slide 84)
//
// The animation data itself (Animation) is shared by every character; the
// controller keeps its own AnimationInstances so the same clip can play at
// different times on different characters.
//
// Typical use:
//
//     controller.init(&animation);
//     controller.addState("Idle", "Idle");
//     controller.addState("Run",  "Run");
//     controller.addTransition("Idle", "Run", AnimationCondition::FloatGreater, "speed", 1.0f);
//     controller.addTransition("Run",  "Idle", AnimationCondition::FloatLess,    "speed", 1.0f);
//     controller.setFloat("speed", 2.0f);
//     controller.update(dt);
//     shader->update(..., "bones", controller.boneMatrices());
// ---------------------------------------------------------------------------

enum class AnimationCondition
{
	AnimationFinished,	// the current clip has played to the end
	Trigger,			// trigger(name) was called since the last update
	FloatGreater,		// float parameter > threshold
	FloatLess			// float parameter < threshold
};

struct AnimationState
{
	std::string name;		// name used by transitions
	std::string animation;	// clip name inside the Animation
	bool loop = true;		// restart when the clip ends?
};

struct AnimationTransition
{
	int from = -1;
	int to = -1;
	AnimationCondition condition = AnimationCondition::AnimationFinished;
	std::string parameter;	// trigger name, or float parameter name
	float threshold = 0.0f;
	float blendTime = 0.2f;	// seconds to blend the two poses
};

class AnimationController
{
public:
	// Maximum bones the blended pose can hold (matches the shader's array)
	static const int MAX_BONES = 256;

	void init(Animation* _animation)
	{
		animation = _animation;

		// the instances do the actual sampling, so they need the data too
		current.animation = animation;
		previous.animation = animation;
	}

	// --- building the graph -------------------------------------------

	int addState(const std::string& name, const std::string& animationName, bool loop = true)
	{
		AnimationState state;
		state.name = name;
		state.animation = animationName;
		state.loop = loop;

		states.push_back(state);
		return (int)states.size() - 1;
	}

	bool hasState(const std::string& name) const
	{
		return findState(name) >= 0;
	}

	int findState(const std::string& name) const
	{
		for (size_t i = 0; i < states.size(); i++)
		{
			if (states[i].name == name)
				return (int)i;
		}
		return -1;
	}

	// Add a transition. "any" as the from state means it can fire from
	// anywhere (the "Any State" node of slide 82), which is how one off
	// actions like roar or death are wired up.
	void addTransition(const std::string& from, const std::string& to,
		AnimationCondition condition, const std::string& parameter = "",
		float threshold = 0.0f, float blendTime = 0.2f)
	{
		const bool fromAnyState = (from == "any");

		AnimationTransition transition;
		transition.from = fromAnyState ? -1 : findState(from);
		transition.to = findState(to);
		transition.condition = condition;
		transition.parameter = parameter;
		transition.threshold = threshold;
		transition.blendTime = blendTime;

		if ((!fromAnyState && transition.from < 0) || transition.to < 0)
			return;		// states have to be added first

		transitions.push_back(transition);
	}

	// --- driving it ---------------------------------------------------

	void setFloat(const std::string& name, float value)
	{
		floats[name] = value;
	}

	float getFloat(const std::string& name) const
	{
		auto found = floats.find(name);
		return (found == floats.end()) ? 0.0f : found->second;
	}

	// Triggers are one frame events: they are cleared once they have been
	// looked at, so a transition firing "attack" does not fire every frame
	void trigger(const std::string& name)
	{
		triggers.insert(name);
	}

	// Jump straight into a state, skipping the conditions (useful for game
	// events such as "the player died")
	void play(const std::string& stateName, float blendTime = 0.2f)
	{
		const int index = findState(stateName);

		if (index < 0 || index == currentState)
			return;

		startState(index, blendTime);
	}

	const std::string& currentStateName() const
	{
		static const std::string none = "none";
		return (currentState < 0) ? none : states[currentState].name;
	}

	// The pose to send to the vertex shader
	Matrix* boneMatrices()
	{
		return blended;
	}

	// --- per frame update --------------------------------------------

	void update(float dt)
	{
		if (animation == nullptr || states.empty())
			return;

		if (currentState < 0)
			startState(0, 0.0f);

		// advance both poses: the old one keeps playing while it is faded out
		current.update(states[currentState].animation, dt, states[currentState].loop);

		if (blending())
		{
			previous.update(states[previousState].animation, dt, false);
			blendElapsed += dt;
		}

		// events can change state, and a state change should be visible this
		// frame, so the transitions are checked before blending the poses
		for (size_t i = 0; i < transitions.size(); i++)
		{
			const AnimationTransition& transition = transitions[i];

			// -1 means "from any state"
			if (transition.from >= 0 && transition.from != currentState)
				continue;

			if (!conditionMet(transition))
				continue;

			startState(transition.to, transition.blendTime);
			break;		// one transition per frame
		}

		blendPoses();

		// a trigger only lasts one frame
		triggers.clear();
	}

private:
	Animation* animation = nullptr;

	std::vector<AnimationState> states;
	std::vector<AnimationTransition> transitions;

	std::map<std::string, float> floats;
	std::set<std::string> triggers;

	int currentState = -1;
	int previousState = -1;

	// Two instances so the outgoing and incoming clips can both be evaluated
	AnimationInstance current;
	AnimationInstance previous;

	float blendElapsed = 0.0f;
	float blendDuration = 0.0f;

	Matrix blended[MAX_BONES];

	bool blending() const
	{
		return previousState >= 0 && blendElapsed < blendDuration;
	}

	void startState(int index, float blendTime)
	{
		previous = current;			// keep the old pose to fade out of
		previousState = currentState;

		currentState = index;
		current.currentAnimation = "";
		current.t = 0.0f;

		blendElapsed = 0.0f;
		blendDuration = blendTime;

		if (blendDuration <= 0.0f)
			previousState = -1;		// hard cut, nothing to fade
	}

	bool conditionMet(const AnimationTransition& transition)
	{
		switch (transition.condition)
		{
		case AnimationCondition::AnimationFinished:
			// a looping clip never finishes, so it cannot drive a transition
			return !states[currentState].loop && current.animationFinished();

		case AnimationCondition::Trigger:
			return triggers.find(transition.parameter) != triggers.end();

		case AnimationCondition::FloatGreater:
			return getFloat(transition.parameter) > transition.threshold;

		case AnimationCondition::FloatLess:
			return getFloat(transition.parameter) < transition.threshold;
		}

		return false;
	}

	// Linear blend between the two poses. Blending the skinning matrices
	// directly is an approximation (a proper blend would interpolate the bone
	// transforms), but for short cross fades it looks the same and costs one
	// lerp per bone.
	void blendPoses()
	{
		const int boneCount = std::min(animation->bonesSize(), MAX_BONES);

		float weight = 1.0f;

		if (blending() && blendDuration > 0.0f)
		{
			weight = std::min(blendElapsed / blendDuration, 1.0f);
		}

		for (int i = 0; i < boneCount; i++)
		{
			const Matrix& to = current.matrices[i];

			if (weight >= 1.0f)
			{
				blended[i] = to;
			}
			else
			{
				const Matrix& from = previous.matrices[i];

				for (int e = 0; e < 16; e++)
				{
					blended[i][e] = from[e] + (to[e] - from[e]) * weight;
				}
			}
		}
	}
};



