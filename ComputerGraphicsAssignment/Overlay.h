#pragma once

#include <Windows.h>
#include <d3d12.h>

#include <string>
#include <vector>

#include "Core.h"
#include "Math.h"

// ---------------------------------------------------------------------------
// Overlay
//
// A tiny 2D renderer for the HUD: solid rectangles and text, drawn on top of
// everything with alpha blending. All the quads for one frame are packed into a
// single dynamic vertex buffer and drawn with one call.
//
// Coordinates are in pixels with the origin in the top left corner, which is how
// a HUD is usually laid out; they are converted to clip space on the CPU, so the
// shaders need no constant buffers at all.
// ---------------------------------------------------------------------------

struct OVERLAY_VERTEX
{
	float pos[2];
	float colour[4];
};

// 5x7 bitmap font. Each row is one byte, the low 5 bits are the pixels, bit 4
// being the leftmost one.
struct OVERLAY_GLYPH
{
	char character;
	unsigned char rows[7];
};

class Overlay
{
public:
	bool init(Core* core, unsigned int maxQuads = 4096)
	{
		capacity = maxQuads;

		D3D12_HEAP_PROPERTIES heapProperties = {};
		heapProperties.Type = D3D12_HEAP_TYPE_UPLOAD;
		heapProperties.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
		heapProperties.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
		heapProperties.CreationNodeMask = 1;
		heapProperties.VisibleNodeMask = 1;

		D3D12_RESOURCE_DESC desc = {};
		desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		desc.Alignment = 0;
		desc.Width = (UINT64)capacity * 6ull * sizeof(OVERLAY_VERTEX);
		desc.Height = 1;
		desc.DepthOrArraySize = 1;
		desc.MipLevels = 1;
		desc.Format = DXGI_FORMAT_UNKNOWN;
		desc.SampleDesc.Count = 1;
		desc.SampleDesc.Quality = 0;
		desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		desc.Flags = D3D12_RESOURCE_FLAG_NONE;

		HRESULT hr = core->device->CreateCommittedResource(&heapProperties, D3D12_HEAP_FLAG_NONE, &desc,
			D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&vertexBuffer));

		if (FAILED(hr))
		{
			char buffer[128];
			sprintf_s(buffer, "Overlay: CreateCommittedResource failed 0x%08X", (unsigned)hr);
			FILE* f = nullptr;
			fopen_s(&f, "init_log.txt", "a");
			if (f) { fprintf(f, "%s\n", buffer); fclose(f); }
			return false;
		}

		hr = vertexBuffer->Map(0, nullptr, reinterpret_cast<void**>(&mapped));

		if (FAILED(hr))
		{
			FILE* f = nullptr;
			fopen_s(&f, "init_log.txt", "a");
			if (f) { fprintf(f, "Overlay: Map failed 0x%08X\n", (unsigned)hr); fclose(f); }
			return false;
		}

		vertexBufferView.BufferLocation = vertexBuffer->GetGPUVirtualAddress();
		vertexBufferView.SizeInBytes = (UINT)desc.Width;
		vertexBufferView.StrideInBytes = sizeof(OVERLAY_VERTEX);

		// The overlay has its own vertex format, so it needs its own input layout
		static const D3D12_INPUT_ELEMENT_DESC elements[] = {
			{ "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 8, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		};

		inputLayoutDesc.NumElements = _countof(elements);
		inputLayoutDesc.pInputElementDescs = elements;

		return true;
	}

	void begin(float screenWidth, float screenHeight)
	{
		width = (screenWidth > 0.0f) ? screenWidth : 1.0f;
		height = (screenHeight > 0.0f) ? screenHeight : 1.0f;
		vertices.clear();
	}

	// Add a filled rectangle, in pixels from the top left corner
	void addRect(float x, float y, float w, float h, const Vec4& colour)
	{
		if (vertices.size() / 6 >= capacity)
			return;

		const float left = x / width * 2.0f - 1.0f;
		const float right = (x + w) / width * 2.0f - 1.0f;
		const float top = 1.0f - y / height * 2.0f;
		const float bottom = 1.0f - (y + h) / height * 2.0f;

		push(left, top, colour);
		push(right, top, colour);
		push(right, bottom, colour);
		push(left, top, colour);
		push(right, bottom, colour);
		push(left, bottom, colour);
	}

	float textWidth(const std::string& text, float pixelSize) const
	{
		// every glyph is 5 pixels wide plus one pixel of spacing
		return (float)text.size() * pixelSize * 6.0f;
	}

	void addText(float x, float y, float pixelSize, const std::string& text, const Vec4& colour)
	{
		float penX = x;

		for (char character : text)
		{
			if (character >= 'a' && character <= 'z')
				character = (char)(character - 'a' + 'A');

			const OVERLAY_GLYPH* glyph = findGlyph(character);

			if (glyph != nullptr)
			{
				for (int row = 0; row < 7; row++)
				{
					const unsigned char bits = glyph->rows[row];

					for (int column = 0; column < 5; column++)
					{
						if ((bits & (1 << (4 - column))) == 0)
							continue;

						addRect(penX + column * pixelSize, y + row * pixelSize,
							pixelSize, pixelSize, colour);
					}
				}
			}

			penX += pixelSize * 6.0f;
		}
	}

	void draw(Core* core)
	{
		if (vertices.empty())
			return;

		memcpy(mapped, vertices.data(), vertices.size() * sizeof(OVERLAY_VERTEX));

		ID3D12GraphicsCommandList4* commandList = core->getCommandList();
		commandList->IASetVertexBuffers(0, 1, &vertexBufferView);
		commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		commandList->DrawInstanced((UINT)vertices.size(), 1, 0, 0);
	}

	// Filled triangle-free quad count added this frame, for debugging
	size_t quadCount() const { return vertices.size() / 6; }

	~Overlay()
	{
		if (vertexBuffer != nullptr)
		{
			vertexBuffer->Unmap(0, nullptr);
			vertexBuffer->Release();
		}
	}

private:
	static void push(std::vector<OVERLAY_VERTEX>& vertices, float x, float y, const Vec4& colour)
	{
		OVERLAY_VERTEX vertex;
		vertex.pos[0] = x;
		vertex.pos[1] = y;
		vertex.colour[0] = colour.x;
		vertex.colour[1] = colour.y;
		vertex.colour[2] = colour.z;
		vertex.colour[3] = colour.w;
		vertices.push_back(vertex);
	}

	void push(float x, float y, const Vec4& colour) { push(vertices, x, y, colour); }

	static const OVERLAY_GLYPH* findGlyph(char character)
	{
		for (const OVERLAY_GLYPH& glyph : GLYPHS)
		{
			if (glyph.character == character)
				return &glyph;
		}

		return nullptr;
	}

	std::vector<OVERLAY_VERTEX> vertices;

	ID3D12Resource* vertexBuffer = nullptr;
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView = {};
	OVERLAY_VERTEX* mapped = nullptr;
	unsigned int capacity = 0;

	float width = 1.0f;
	float height = 1.0f;

public:
	D3D12_INPUT_LAYOUT_DESC inputLayoutDesc = {};

private:
	// 5x7 font: digits, the upper case letters used by the HUD, and a few
	// punctuation marks
	static constexpr OVERLAY_GLYPH GLYPHS[] = {
		{ ' ', { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 } },
		{ '0', { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E } },
		{ '1', { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E } },
		{ '2', { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F } },
		{ '3', { 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E } },
		{ '4', { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 } },
		{ '5', { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E } },
		{ '6', { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E } },
		{ '7', { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 } },
		{ '8', { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E } },
		{ '9', { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C } },
		{ 'A', { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
		{ 'B', { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E } },
		{ 'C', { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E } },
		{ 'D', { 0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E } },
		{ 'E', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F } },
		{ 'F', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 } },
		{ 'G', { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F } },
		{ 'H', { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
		{ 'I', { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E } },
		{ 'J', { 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C } },
		{ 'K', { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 } },
		{ 'L', { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F } },
		{ 'M', { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 } },
		{ 'N', { 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11 } },
		{ 'O', { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
		{ 'P', { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 } },
		{ 'Q', { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D } },
		{ 'R', { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 } },
		{ 'S', { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E } },
		{ 'T', { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } },
		{ 'U', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
		{ 'V', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 } },
		{ 'W', { 0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11 } },
		{ 'X', { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 } },
		{ 'Y', { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 } },
		{ 'Z', { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F } },
		{ '/', { 0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10 } },
		{ ':', { 0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00 } },
		{ '.', { 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x06 } },
		{ '-', { 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 } },
		{ '+', { 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00 } },
		{ '%', { 0x11, 0x02, 0x02, 0x04, 0x08, 0x08, 0x11 } },
		{ '!', { 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04 } },
	};
};
