#pragma once

#include <string>

// ---------------------------------------------------------------------------
// Prop textures
//
// The military props in the asset pack (mountains, rocks, walls, barriers, guns,
// the shed and the towers) were modelled against a blank white atlas, so with
// their own material they render as grey clay. They cannot be given UVs now, but
// their material can be swapped for one of the tiling surface textures in the
// pack, which is what this table does.
//
// The match is by model file prefix, so every Wall_0xx piece gets the same brick
// texture and every mountain the same rock. The first matching row wins, so put
// more specific prefixes above more general ones.
// ---------------------------------------------------------------------------

struct PropTexture
{
	const char* modelPrefix;
	const char* albedo;
};

inline const char* propAlbedoFor(const std::string& modelFile)
{
	static const PropTexture table[] = {
		// mountains and rocks: rock surfaces
		{ "Models/mountain_", "Models/Textures/Stone_18-512x512.png" },
		{ "Models/rock_", "Models/Textures/Stone_09-512x512.png" },

		// walls: brick and riveted steel
		{ "Models/concrete_wall", "Models/Textures/Bricks_23-512x512.png" },
		{ "Models/protective_wall", "Models/Textures/Metal_21-512x512.png" },
		{ "Models/Wall_", "Models/Textures/Metal_19-512x512.png" },

		// the long low obstacle walls are sheet metal
		{ "Models/obstacle_", "Models/Textures/Metal_01-512x512.png" },

		// sandbag barriers and the tents are canvas
		{ "Models/barrier_", "Models/Textures/Cloth_19-512x512.png" },
		{ "Models/tent_", "Models/Textures/Cloth_19-512x512.png" },

		// guns
		{ "Models/machine_gun_", "Models/Textures/Metal_19-512x512.png" },
		{ "Models/mortar_", "Models/Textures/Metal_19-512x512.png" },

		// timber: the shed and the observation towers
		{ "Models/building_", "Models/Textures/Wood_02-512x512.png" },
		{ "Models/observation_tower_", "Models/Textures/Wood_25-512x512.png" },
	};

	for (const PropTexture& entry : table)
	{
		const std::string prefix = entry.modelPrefix;

		if (modelFile.rfind(prefix, 0) == 0)
			return entry.albedo;
	}

	return nullptr;
}
