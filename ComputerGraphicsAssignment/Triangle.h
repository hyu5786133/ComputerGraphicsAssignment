#pragma once

#include <Windows.h>
#include <d3d12.h>

#include "Math.h"

class Core;

// ---------------------------------------------------------------------------
// ScreenSpaceTriangle (slides 14 - 23)
//
// Screen space position + colour per vertex (slide 15). The triangle is
// already in clip space (z = 0), so the vertex shader can pass it straight
// through (slide 62).
// ---------------------------------------------------------------------------
struct PRIM_VERTEX
{
	Vec3 position;
	Colour colour;
};

class ScreenSpaceTriangle
{
public:
	ScreenSpaceTriangle();
	~ScreenSpaceTriangle();

	PRIM_VERTEX vertices[3];

	// The layout describes how the bytes of PRIM_VERTEX map onto the shader's
	// VS_INPUT (slide 22). It has to be handed to the PSO when that is created.
	D3D12_INPUT_ELEMENT_DESC inputLayout[2];
	D3D12_INPUT_LAYOUT_DESC inputLayoutDesc;

	void init(Core* core, void* vertices, int vertexSizeInBytes, int numVertices);
	void draw(Core* core);

private:
	ID3D12Resource* vertexBuffer = nullptr;
	D3D12_VERTEX_BUFFER_VIEW vbView = {};
	unsigned int numVertices = 0;
};
