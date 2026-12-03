#pragma once

#include <map>
#include <string>

#include "Core.h"
#include "Texture.h"

// ---------------------------------------------------------------------------
// TextureManager (slide 105)
//
// Links a filename to a loaded Texture and makes sure each file is only loaded
// once, no matter how many meshes ask for it.
// ---------------------------------------------------------------------------
class TextureManager
{
public:
	~TextureManager()
	{
		for (auto& entry : textures)
		{
			delete entry.second;
		}
	}

	// Returns the texture for this filename, loading it the first time.
	// Returns nullptr if the file cannot be read.
	Texture* get(Core* core, const std::string& filename)
	{
		auto existing = textures.find(filename);
		if (existing != textures.end())
		{
			return existing->second;
		}

		Texture* texture = new Texture();

		if (!texture->init(core, filename))
		{
			delete texture;
			return nullptr;
		}

		textures[filename] = texture;
		return texture;
	}

	size_t count() const
	{
		return textures.size();
	}

private:
	std::map<std::string, Texture*> textures;
};
