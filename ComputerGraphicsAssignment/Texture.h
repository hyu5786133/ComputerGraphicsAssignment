#pragma once

#include <Windows.h>
#include <d3d12.h>
#include <string>
#include <vector>

#include "Core.h"
#include "stb_image.h"

// ---------------------------------------------------------------------------
// Texture (slides 98 - 104)
//
// An image file on the GPU: stb_image decodes the file into RGBA bytes, the
// pixels are copied into a GPU resource through the usual upload heap, and a
// shader resource view is written into the shared SRV heap.
//
// heapOffset is the slot in that heap, which is how the draw code tells the
// shader which texture to sample (slide 107).
// ---------------------------------------------------------------------------
class Texture
{
public:
	ID3D12Resource* tex = nullptr;
	int heapOffset = -1;
	int width = 0;
	int height = 0;
	std::string filename;

	Texture() = default;
	Texture(const Texture&) = delete;
	Texture& operator=(const Texture&) = delete;

	~Texture()
	{
		if (tex != nullptr)
			tex->Release();
	}

	// slide 99: load the file with stb_image
	bool init(Core* core, const std::string& _filename)
	{
		filename = _filename;

		int channels = 0;

		// 4 channels forces RGBA, so there is always an alpha channel for the
		// transparency cutout (slide 32) and a predictable row layout
		unsigned char* data = stbi_load(filename.c_str(), &width, &height, &channels, 4);
		if (data == nullptr)
		{
			return false;
		}

		const bool created = createFromPixels(core, width, height, data);

		stbi_image_free(data);

		return created;
	}

	// Create a texture straight from RGBA bytes. Used by init() above, and by
	// code that needs a texture with no file behind it (a flat normal map, for
	// a material that has no normal map of its own).
	bool createFromPixels(Core* core, int _width, int _height, const unsigned char* pixels)
	{
		width = _width;
		height = _height;

		// slide 102: allocate the texture in GPU memory
		D3D12_HEAP_PROPERTIES heapDesc = {};
		heapDesc.Type = D3D12_HEAP_TYPE_DEFAULT;
		heapDesc.CreationNodeMask = 1;
		heapDesc.VisibleNodeMask = 1;

		D3D12_RESOURCE_DESC textureDesc = {};
		textureDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
		textureDesc.Width = width;
		textureDesc.Height = height;
		textureDesc.DepthOrArraySize = 1;
		textureDesc.MipLevels = 1;
		textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		textureDesc.SampleDesc.Count = 1;
		textureDesc.SampleDesc.Quality = 0;
		textureDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
		textureDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

		HRESULT hr = core->device->CreateCommittedResource(&heapDesc, D3D12_HEAP_FLAG_NONE, &textureDesc,
			D3D12_RESOURCE_STATE_COPY_DEST, NULL, IID_PPV_ARGS(&tex));
		if (FAILED(hr))
		{
			return false;
		}

		// slide 103: a texture copy has to respect the GPU's row pitch, which
		// is 256 byte aligned - so repack the pixels from tightly packed rows
		// into rows of that pitch
		D3D12_RESOURCE_DESC desc = tex->GetDesc();
		UINT64 totalSize = 0;
		D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint = {};
		core->device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, NULL, NULL, &totalSize);

		const unsigned int rowPitch = footprint.Footprint.RowPitch;
		const unsigned int sourcePitch = (unsigned int)width * 4;

		std::vector<unsigned char> alignedPixels((size_t)rowPitch * height, 0);

		for (int y = 0; y < height; y++)
		{
			memcpy(&alignedPixels[(size_t)y * rowPitch], &pixels[(size_t)y * sourcePitch], sourcePitch);
		}

		core->uploadResource(tex, &alignedPixels[0], (unsigned int)((size_t)rowPitch * height),
			D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &footprint);

		// slide 104: create the shader resource view for the texture and store
		// its position in the SRV heap
		D3D12_CPU_DESCRIPTOR_HANDLE srvHandle = core->srvHeap.getNextCPUHandle();

		D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
		srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		srvDesc.Format = textureDesc.Format;
		srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
		srvDesc.Texture2D.MipLevels = 1;
		core->device->CreateShaderResourceView(tex, &srvDesc, srvHandle);

		heapOffset = core->srvHeap.used - 1;

		return true;
	}
};
