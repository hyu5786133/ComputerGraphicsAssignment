#pragma once

#include <algorithm>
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

	// True if anything in the world stands between two points. Used for the
	// enemy's line of sight: a soldier will not shoot through a tree trunk.
	bool rayBlocked(const Vec3& from, const Vec3& to) const
	{
		const Vec3 delta = to - from;
		const float distance = sqrtf(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);

		if (distance < 1e-4f)
			return false;

		const Vec3 direction = delta * (1.0f / distance);

		for (const AABB& box : boxes)
		{
			// slab test, the same one the player's shots use
			float tMin = 0.0f;
			float tMax = distance;
			bool hit = true;

			for (int axis = 0; axis < 3 && hit; axis++)
			{
				const float origin = (axis == 0) ? from.x : (axis == 1) ? from.y : from.z;
				const float dir = (axis == 0) ? direction.x : (axis == 1) ? direction.y : direction.z;
				const float lo = (axis == 0) ? box.min.x : (axis == 1) ? box.min.y : box.min.z;
				const float hi = (axis == 0) ? box.max.x : (axis == 1) ? box.max.y : box.max.z;

				if (fabsf(dir) < 1e-6f)
				{
					// parallel to this slab: blocked only if it starts outside it
					if (origin < lo || origin > hi)
						hit = false;

					continue;
				}

				float t1 = (lo - origin) / dir;
				float t2 = (hi - origin) / dir;

				if (t1 > t2)
				{
					const float temp = t1;
					t1 = t2;
					t2 = temp;
				}

				tMin = std::max(tMin, t1);
				tMax = std::min(tMax, t2);

				if (tMin > tMax)
					hit = false;
			}

			if (hit)
				return true;
		}

		return false;
	}

private:
	std::vector<AABB> boxes;
};
