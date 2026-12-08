#pragma once

#include <Windows.h>
#include <vector>

#include "Animation.h"
#include "ConstantBuffer.h"
#include "Core.h"
#include "Math.h"
#include "Mesh.h"
#include "PSO.h"
#include "Shader.h"
#include "ShaderManager.h"
#include "Texture.h"
#include "TextureManager.h"

// ---------------------------------------------------------------------------
// Scene
//
// Everything that is needed to draw: the geometry, the pipeline state that
// matches it, and the shaders (which own their reflected constant buffers).
// Main just turns the crank on it once per frame.
//
// The scene is the plane from the Geometry lecture (slide 22) with a cube
// (slides 27 - 31) and a sphere (slides 34 - 37) standing on it, seen by a
// camera orbiting the whole thing (slide 25).
// ---------------------------------------------------------------------------
class Scene
{
public:
	// Compiles the shaders through the manager, reflects their constant
	// buffers and builds the pipeline states
	bool init(Core* core, ShaderManager& shaderManager);

	// Update the animation and rebuild the matrices
	void update(float dt, float width, float height);

	// Fill the constant buffer and record the draw calls for this frame
	void draw(Core* core);

private:
	// One mesh plus the world matrix and texture it is drawn with
	void drawMesh(Core* core, GeneralMesh& mesh, const Matrix& world, Texture* texture);

	PSOManager psos;
	TextureManager textureManager;

	GeneralMesh plane;
	GeneralMesh cube;
	GeneralMesh sphere;

	// A model file can hold several meshes (the acacia has one), so they are
	// kept in a vector and all drawn with the same world matrix
	std::vector<GeneralMesh> modelMeshes;

	// The texture each mesh is drawn with, in the same order as modelMeshes
	std::vector<Texture*> modelTextures;

	// Textures for the shapes we generate ourselves
	Texture* planeTexture = nullptr;
	Texture* cubeTexture = nullptr;
	Texture* sphereTexture = nullptr;

	// --- animated model (Animation slides 58 - 68) ---------------------
	std::vector<GeneralMesh> animatedMeshes;
	std::vector<Texture*> animatedTextures;
	Animation animatedAnimation;
	AnimationInstance animatedInstance;
	Shader* animatedVertexShader = nullptr;
	Matrix animatedWorld;

	Shader* meshVertexShader = nullptr;
	Shader* meshPixelShader = nullptr;

	float time = 0.0f;

	// Matrices for the mesh shader. Our convention is column vector, so
	// viewProjection = projection * view means "view first, then project".
	Matrix view;
	Matrix projection;
	Matrix viewProjection;

	// Per mesh model -> world transforms
	Matrix planeWorld;
	Matrix cubeWorld;
	Matrix sphereWorld;
	Matrix modelWorld;
};
