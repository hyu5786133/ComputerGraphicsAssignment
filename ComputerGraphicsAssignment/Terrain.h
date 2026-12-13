#pragma once

#include <cmath>
#include <vector>

#include "Math.h"

// ---------------------------------------------------------------------------
// Terrain
//
// The ground is a height field built from value noise: a hash turns integer grid
// coordinates into pseudo-random values, four of those are interpolated
// smoothly, and two octaves of that give gentle hills. Nothing is stored per
// position, so the height can be asked for anywhere (the player, the enemies,
// every prop) and the renderer samples the same function to build the mesh.
//
// The mesh is one grid, so the whole ground is a single draw call.
// ---------------------------------------------------------------------------

class Terrain
{
public:
	void init(float _halfSize, float cellSize, float _amplitude, unsigned int seed)
	{
		halfSize = _halfSize;
		amplitude = _amplitude;
		centre = seed;

		cells = (int)std::ceil((halfSize * 2.0f) / cellSize);
		gridCellSize = (halfSize * 2.0f) / (float)cells;
	}

	// Height of the ground at a world position
	float heightAt(float x, float z) const
	{
		// Large, slow hills plus a small detail octave. The flat area around the
		// spawn keeps the player from starting on a slope.
		const float hills = valueNoise(x * 0.012f, z * 0.012f) - 0.5f;
		const float detail = valueNoise(x * 0.05f + 13.7f, z * 0.05f - 7.3f) - 0.5f;

		float height = (hills * 1.7f + detail * 0.35f) * amplitude;

		// flatten the middle of the map so the camp is not on a hillside
		const float distanceFromCentre = sqrtf(x * x + z * z);
		const float flatRadius = 22.0f;
		const float blend = std::min(1.0f, std::max(0.0f, (distanceFromCentre - flatRadius) / 26.0f));
		height *= blend;

		return height;
	}

	// Normal of the ground, from finite differences of the height field
	Vec3 normalAt(float x, float z) const
	{
		const float delta = 0.6f;
		const float left = heightAt(x - delta, z);
		const float right = heightAt(x + delta, z);
		const float back = heightAt(x, z - delta);
		const float front = heightAt(x, z + delta);

		return Vec3(left - right, 2.0f * delta, back - front).normalize();
	}

	// Builds the grid into two vectors: one draw call for the whole ground
	void buildMesh(std::vector<STATIC_VERTEX>& vertices, std::vector<unsigned int>& indices) const
	{
		// the texture repeats every four metres
		const float tiles = (halfSize * 2.0f) / 4.0f;

		vertices.clear();
		indices.clear();

		for (int z = 0; z <= cells; z++)
		{
			for (int x = 0; x <= cells; x++)
			{
				const float wx = -halfSize + x * gridCellSize;
				const float wz = -halfSize + z * gridCellSize;

				const Vec3 position(wx, heightAt(wx, wz), wz);
				const Vec3 normal = normalAt(wx, wz);

				STATIC_VERTEX vertex = {};
				vertex.pos = position;
				vertex.normal = normal;
				vertex.tangent = Vec4(1.0f, 0.0f, 0.0f, 1.0f);
				vertex.tu = (float)x / (float)cells * tiles;
				vertex.tv = (float)z / (float)cells * tiles;

				vertices.push_back(vertex);
			}
		}

		for (int z = 0; z < cells; z++)
		{
			for (int x = 0; x < cells; x++)
			{
				const unsigned int topLeft = (unsigned int)(z * (cells + 1) + x);
				const unsigned int topRight = topLeft + 1;
				const unsigned int bottomLeft = topLeft + (unsigned int)(cells + 1);
				const unsigned int bottomRight = bottomLeft + 1;

				indices.push_back(bottomLeft);
				indices.push_back(topRight);
				indices.push_back(topLeft);

				indices.push_back(topRight);
				indices.push_back(bottomLeft);
				indices.push_back(bottomRight);
			}
		}
	}

	float getHalfSize() const { return halfSize; }
	float getAmplitude() const { return amplitude; }
	int getCells() const { return cells; }

private:
	// Hash an integer grid point into a pseudo-random number in 0..1
	static float hash(int x, int z, unsigned int seed)
	{
		unsigned int h = (unsigned int)x * 374761393u + (unsigned int)z * 668265263u + seed * 2246822519u;
		h = (h ^ (h >> 13)) * 1274126177u;
		h ^= h >> 16;
		return (float)(h & 0xFFFFFF) / (float)0xFFFFFF;
	}

	static float smoothStep(float t)
	{
		return t * t * (3.0f - 2.0f * t);
	}

	// Value noise: hash four grid corners and interpolate between them
	float valueNoise(float x, float z) const
	{
		const float fx = floorf(x);
		const float fz = floorf(z);
		const int ix = (int)fx;
		const int iz = (int)fz;

		const float tx = smoothStep(x - fx);
		const float tz = smoothStep(z - fz);

		const float v00 = hash(ix, iz, centre);
		const float v10 = hash(ix + 1, iz, centre);
		const float v01 = hash(ix, iz + 1, centre);
		const float v11 = hash(ix + 1, iz + 1, centre);

		const float bottom = v00 + (v10 - v00) * tx;
		const float top = v01 + (v11 - v01) * tx;

		return bottom + (top - bottom) * tz;
	}

	float halfSize = 60.0f;
	float amplitude = 1.6f;
	float gridCellSize = 1.0f;
	int cells = 120;
	unsigned int centre = 1;
};
