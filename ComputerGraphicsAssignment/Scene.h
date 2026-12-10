#pragma once

#include <Windows.h>
#include <string>
#include <vector>

#include "Animation.h"
#include "AnimationController.h"
#include "ConstantBuffer.h"
#include "Core.h"
#include "Math.h"
#include "Mesh.h"
#include "PSO.h"
#include "Shader.h"
#include "ShaderManager.h"
#include "Texture.h"
#include "TextureManager.h"
#include "Window.h"

// ---------------------------------------------------------------------------
// Scene
//
// Everything that is needed to draw: the geometry, the pipeline state that
// matches it, and the shaders (which own their reflected constant buffers).
// Main just turns the crank on it once per frame.
//
// The scene is the plane from the Geometry lecture with a cube, a sphere, a
// tree and an animated T-rex standing on it, lit by one directional light and
// seen by a camera that orbits the whole thing.
// ---------------------------------------------------------------------------

// A mesh is drawn with an albedo texture and a normal map. Materials that have
// no normal map point at a 1x1 flat one, so the shader can always sample
// something sensible.
struct MeshMaterial
{
	Texture* albedo = nullptr;
	Texture* normalMap = nullptr;
};

class Scene
{
public:
	// Compiles the shaders through the manager, reflects their constant
	// buffers and builds the pipeline states
	bool init(Core* core, ShaderManager& shaderManager);

	// Update the animation, the light and rebuild the matrices
	void update(float dt, Window& win);

	// Fill the constant buffers and record the draw calls for this frame
	void draw(Core* core);

	// Name of the animation state the character is in, for the window title
	const std::string& animationState() const { return animatedController.currentStateName(); }
	float animationSpeedValue() const { return animationSpeed; }

private:
	// One mesh plus the world matrix and material it is drawn with
	void drawMesh(Core* core, GeneralMesh& mesh, const Matrix& world, const MeshMaterial& material);

	// True on the frame a key goes down, so one key press fires one event
	bool keyPressed(Window& win, int key);

	void updateAnimationInput(Window& win, float dt);

	// Builds the states and transitions for the T-rex (slide 86)
	void initAnimationController();

	// Uploads the lighting values to the pixel shader's constant buffer
	void updateLighting(Core* core);

	PSOManager psos;
	TextureManager textureManager;

	// A 1x1 flat normal map (128, 128, 255) for materials without one
	Texture flatNormalMap;

	GeneralMesh plane;
	GeneralMesh cube;
	GeneralMesh sphere;

	MeshMaterial planeMaterial;
	MeshMaterial cubeMaterial;
	MeshMaterial sphereMaterial;

	// A model file can hold several meshes (the acacia has one), so they are
	// kept in a vector and all drawn with the same world matrix
	std::vector<GeneralMesh> modelMeshes;
	std::vector<MeshMaterial> modelMaterials;

	// --- animated model (Animation slides 58 - 68) ---------------------
	std::vector<GeneralMesh> animatedMeshes;
	std::vector<MeshMaterial> animatedMaterials;
	Animation animatedAnimation;
	AnimationController animatedController;
	Shader* animatedVertexShader = nullptr;
	Matrix animatedWorld;

	float animationSpeed = 0.0f;

	Shader* meshVertexShader = nullptr;
	Shader* meshPixelShader = nullptr;

	float time = 0.0f;

	// Matrices for the mesh shader. Our convention is column vector, so
	// viewProjection = projection * view means "view first, then project".
	Vec3 cameraPosition;
	Matrix view;
	Matrix projection;
	Matrix viewProjection;

	// Per mesh model -> world transforms
	Matrix planeWorld;
	Matrix cubeWorld;
	Matrix sphereWorld;
	Matrix modelWorld;

	// Lighting, in the pixel shader's constant buffer
	Vec4 lightDirection;
	Vec4 lightColour;
	Vec4 lightCamera;
};
