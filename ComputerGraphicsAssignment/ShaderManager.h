#pragma once

#include <map>
#include <string>

#include "Shader.h"

// ---------------------------------------------------------------------------
// ShaderManager (slides 93 - 95)
//
// Compiling a shader takes a while, and the same shader is usually needed by
// many materials, so each one is compiled once and then looked up by name.
// The HLSL itself is read from a .txt file (slide 65).
//
// std::map is used rather than unordered_map because its nodes never move:
// the Shader* returned here stays valid while more shaders are added.
// ---------------------------------------------------------------------------
class ShaderManager
{
public:
	// Returns the named shader, compiling it the first time it is asked for.
	// Returns nullptr if the file cannot be read or does not compile (the
	// reason is reported by Shader::compileFromFile).
	Shader* get(const std::string& name, const std::string& filename,
		const char* entryPoint, const char* target)
	{
		auto existing = shaders.find(name);
		if (existing != shaders.end())
		{
			return &existing->second;
		}

		Shader shader;
		if (!shader.compileFromFile(filename, entryPoint, target))
		{
			return nullptr;
		}

		auto inserted = shaders.insert({ name, std::move(shader) });
		return &inserted.first->second;
	}

	size_t count() const
	{
		return shaders.size();
	}

private:
	std::map<std::string, Shader> shaders;
};
