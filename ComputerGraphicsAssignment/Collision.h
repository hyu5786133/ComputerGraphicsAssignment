#pragma once

#include <vector>

#include "Math.h"

// ---------------------------------------------------------------------------
// Axis aligned bounding box collision
//
// The game world is a list of boxes (one per obstacle) plus the ground plane.
// The player is a box too, and is moved one axis at a time: if the new position
// overlaps anything, that axis is undone. Moving axis by axis is what makes the
// player slide along a wall instead of sticking to it.
// ---------------------------------------------------------------------------
struct AABB
{
	Vec3 min;
	Vec3 max;

	static AABB fromCentreAndHalfExtents(const Vec3& centre, const Vec3& halfExtents)
	{
		AABB box;
		box.min = centre - halfExtents;
		box.max = centre + halfExtents;
		return box;
	}

	Vec3 centre() const
	{
		return (min + max) * 0.5f;
	}

	Vec3 size() const
	{
		return max - min;
	}

	bool intersects(const AABB& other) const
	{
		return (min.x <= other.max.x && max.x >= other.min.x)
			&& (min.y <= other.max.y && max.y >= other.min.y)
			&& (min.z <= other.max.z && max.z >= other.min.z);
	}
};

class CollisionWorld
{
public:
	void addBox(const AABB& box)
	{
		boxes.push_back(box);
	}

	void clear()
	{
		boxes.clear();
	}

	const std::vector<AABB>& getBoxes() const
	{
		return boxes;
	}

	size_t size() const
	{
		return boxes.size();
	}

	// True if this box overlaps any obstacle
	bool collides(const AABB& box) const
	{
		for (const AABB& obstacle : boxes)
		{
			if (box.intersects(obstacle))
				return true;
		}

		return false;
	}

private:
	std::vector<AABB> boxes;
};
