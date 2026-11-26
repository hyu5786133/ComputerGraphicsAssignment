#pragma once

#include <Windows.h>
#include <d3d12.h>
#include <cstring>

#include "Core.h"

// ---------------------------------------------------------------------------
// ConstantBuffer (slides 96 - 100)
//
// Constant buffers are the small blocks of data that are sent to the shaders
// (matrices, time, light directions ...). In DX12 a buffer cannot live in CPU
// accessible memory that is written every frame, so the resource is created in
// the UPLOAD heap and mapped once; the CPU then writes straight into the
// mapped pointer.
//
// Three rules make it work (slides 49 - 51):
//   * each constant buffer must be 256 byte aligned,
//   * the CPU writes to a copy per frame (a "ring buffer"), so frame N+1 does
//     not overwrite data the GPU is still reading for frame N,
//   * the data has to stay valid until the draw call has been executed.
//
// Not used yet - it comes in with the "pulsing triangle" step.
// ---------------------------------------------------------------------------
class ConstantBuffer
{
public:
	ID3D12Resource* constantBuffer = nullptr;
	unsigned char* buffer = nullptr;
	unsigned int cbSizeInBytes = 0;

	void init(Core* core, unsigned int sizeInBytes, int frames)
	{
		// 256 byte alignment, and multiply by the number of frames in flight
		// (slide 98)
		cbSizeInBytes = (sizeInBytes + 255) & ~255u;

		D3D12_HEAP_PROPERTIES heapprops = {};
		heapprops.Type = D3D12_HEAP_TYPE_UPLOAD;
		heapprops.CreationNodeMask = 1;
		heapprops.VisibleNodeMask = 1;

		D3D12_RESOURCE_DESC cbDesc = {};
		cbDesc.Width = cbSizeInBytes * frames;
		cbDesc.Height = 1;
		cbDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		cbDesc.DepthOrArraySize = 1;
		cbDesc.MipLevels = 1;
		cbDesc.SampleDesc.Count = 1;
		cbDesc.SampleDesc.Quality = 0;
		cbDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		cbDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

		check(core->device->CreateCommittedResource(&heapprops, D3D12_HEAP_FLAG_NONE, &cbDesc,
			D3D12_RESOURCE_STATE_GENERIC_READ, NULL, IID_PPV_ARGS(&constantBuffer)),
			"CreateCommittedResource (constant buffer)");

		// Map once and keep the pointer: the upload heap is CPU visible, so
		// every update is just a memcpy
		check(constantBuffer->Map(0, NULL, (void**)&buffer), "Map constant buffer");
	}

	void update(void* data, unsigned int sizeInBytes, int frame)
	{
		if (buffer == nullptr || sizeInBytes > cbSizeInBytes)
			return;

		memcpy(buffer + (frame * cbSizeInBytes), data, sizeInBytes);
	}

	D3D12_GPU_VIRTUAL_ADDRESS getGPUAddress(int frame)
	{
		return constantBuffer->GetGPUVirtualAddress() + (frame * cbSizeInBytes);
	}

	~ConstantBuffer()
	{
		if (constantBuffer != nullptr)
		{
			constantBuffer->Unmap(0, NULL);
			constantBuffer->Release();
		}
	}
};
