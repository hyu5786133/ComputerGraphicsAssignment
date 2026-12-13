#pragma once

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <Windows.h>

#include "Math.h"

// ---------------------------------------------------------------------------
// Level file
//
// The level is described by a plain text file (Level.txt) so that it can be
// edited without recompiling, and so that a level designer does not need to
// touch C++ at all. One command per line, '#' starts a comment:
//
//   terrain   <halfSize> <amplitude> <seed> <albedoTexture> <normalTexture>
//   floor     <halfSize> <albedoTexture> <normalTexture>
//   mesh      <modelFile> <x> <y> <z> <yawDegrees> <scale> [collisionScale]
//   character <modelFile> <x> <y> <z> <yawDegrees> <scale>
//   light     <dx> <dy> <dz> <r> <g> <b> <intensity> <ambient>
//   player    <x> <y> <z> <yawDegrees>
//
// Every `mesh` line is one object in the world. Objects that use the same model
// file are grouped together when the level is built, so one tree model drawn
// with instancing can appear as many trees.
// ---------------------------------------------------------------------------

struct LevelMesh
{
	std::string model;
	Vec3 position = Vec3(0, 0, 0);
	float yawDegrees = 0.0f;
	float scale = 1.0f;
	float collisionScale = 1.0f;
};

struct LevelCharacter
{
	std::string model;
	Vec3 position = Vec3(0, 0, 0);
	float yawDegrees = 0.0f;
	float scale = 1.0f;
};

struct LevelDefinition
{
	// ground
	float floorHalfSize = 30.0f;
	std::string floorAlbedo;
	std::string floorNormal;

	// height field: half the map is floorHalfSize, hills go up to +/- amplitude
	float terrainAmplitude = 0.0f;		// 0 keeps the ground flat
	unsigned int terrainSeed = 7;

	// lighting
	Vec3 lightDirection = Vec3(0.35f, 0.85f, 0.45f);
	Vec3 lightColour = Vec3(1.0f, 0.96f, 0.88f);
	float lightIntensity = 1.0f;
	float ambient = 0.25f;

	// player start
	Vec3 playerStart = Vec3(0, 0, -12);
	float playerYawDegrees = 0.0f;

	std::vector<LevelMesh> meshes;
	std::vector<LevelCharacter> characters;
};

// Parses the level file. Anything it does not understand is reported and
// skipped, so one bad line cannot stop the level from loading.
inline bool loadLevelFile(const std::string& filename, LevelDefinition& level)
{
	std::ifstream file(filename);

	if (file.good() == false)
		return false;

	std::string line;
	int lineNumber = 0;

	while (std::getline(file, line))
	{
		lineNumber++;

		// strip comments
		const size_t comment = line.find('#');

		if (comment != std::string::npos)
			line = line.substr(0, comment);

		std::istringstream stream(line);
		std::string command;

		if (!(stream >> command))
			continue;		// blank line

		if (command == "terrain")
		{
			stream >> level.floorHalfSize >> level.terrainAmplitude >> level.terrainSeed
				>> level.floorAlbedo >> level.floorNormal;
		}
		else if (command == "floor")
		{
			stream >> level.floorHalfSize >> level.floorAlbedo >> level.floorNormal;
		}
		else if (command == "mesh")
		{
			LevelMesh mesh;

			if (!(stream >> mesh.model >> mesh.position.x >> mesh.position.y >> mesh.position.z
				>> mesh.yawDegrees >> mesh.scale))
			{
				OutputDebugStringA(("Level.txt line " + std::to_string(lineNumber) + ": bad mesh line\n").c_str());
				continue;
			}

			// optional extra column
			if (!(stream >> mesh.collisionScale))
				mesh.collisionScale = 1.0f;

			level.meshes.push_back(mesh);
		}
		else if (command == "character")
		{
			LevelCharacter character;

			if (!(stream >> character.model >> character.position.x >> character.position.y
				>> character.position.z >> character.yawDegrees >> character.scale))
			{
				OutputDebugStringA(("Level.txt line " + std::to_string(lineNumber) + ": bad character line\n").c_str());
				continue;
			}

			level.characters.push_back(character);
		}
		else if (command == "light")
		{
			stream >> level.lightDirection.x >> level.lightDirection.y >> level.lightDirection.z
				>> level.lightColour.x >> level.lightColour.y >> level.lightColour.z
				>> level.lightIntensity >> level.ambient;
		}
		else if (command == "player")
		{
			stream >> level.playerStart.x >> level.playerStart.y >> level.playerStart.z
				>> level.playerYawDegrees;
		}
		else
		{
			OutputDebugStringA(("Level.txt line " + std::to_string(lineNumber) + ": unknown command\n").c_str());
		}
	}

	return true;
}
