#pragma once

#include <Windows.h>
#include <d3d12.h>
#include <cstring>
#include <map>
#include <string>

#include "Core.h"

// ---------------------------------------------------------------------------
// ConstantBuffer (slides 96 - 99 and 111 - 124)
//
// One block of 256 byte aligned GPU memory per draw call, all inside a single
// upload heap resource, used as a ring buffer: write the current slot, bind it,
// then move to the next slot.
//
// The layout is not hard coded: the name and the offset/size of every variable
// come out of the shader's reflection data (see Shader::reflect), so the CPU
// code only has to know the *names* of the variables.
// ---------------------------------------------------------------------------
struct ConstantBufferVariable
{
	unsigned int offset;
	unsigned int size;
};

class ConstantBuffer
{
public:
	ID3D12Resource* constantBuffer = nullptr;
	unsigned char* buffer = nullptr;
	unsigned int cbSizeInBytes = 0;
	unsigned int maxDrawCalls = 0;
	unsigned int offsetIndex = 0;

	std::string name;		// constant buffer name, straight from the shader
	std::map<std::string, ConstantBufferVariable> constantBufferData;

	ConstantBuffer() = default;
	ConstantBuffer(const ConstantBuffer&) = delete;
	ConstantBuffer& operator=(const ConstantBuffer&) = delete;

	ConstantBuffer(ConstantBuffer&& other) noexcept
	{
		*this = std::move(other);
	}

	ConstantBuffer& operator=(ConstantBuffer&& other) noexcept
	{
		if (this != &other)
		{
			release();

			constantBuffer = other.constantBuffer;
			buffer = other.buffer;
			cbSizeInBytes = other.cbSizeInBytes;
			maxDrawCalls = other.maxDrawCalls;
			offsetIndex = other.offsetIndex;
			name = std::move(other.name);
			constantBufferData = std::move(other.constantBufferData);

			other.constantBuffer = nullptr;
			other.buffer = nullptr;
		}
		return *this;
	}

	~ConstantBuffer()
	{
		release();
	}

	// slide 120: one 256 byte aligned block per draw call, all in one resource
	void init(Core* core, unsigned int sizeInBytes, unsigned int _maxDrawCalls = 1024)
	{
		cbSizeInBytes = (sizeInBytes + 255) & ~255u;
		maxDrawCalls = _maxDrawCalls;
		offsetIndex = 0;

		const unsigned int totalSize = cbSizeInBytes * maxDrawCalls;

		D3D12_HEAP_PROPERTIES heapprops = {};
		heapprops.Type = D3D12_HEAP_TYPE_UPLOAD;
		heapprops.CreationNodeMask = 1;
		heapprops.VisibleNodeMask = 1;

		D3D12_RESOURCE_DESC cbDesc = {};
		cbDesc.Width = totalSize;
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

		check(constantBuffer->Map(0, NULL, (void**)&buffer), "Map constant buffer");
	}

	// slide 121: write one variable into the current block
	void update(std::string variableName, const void* data)
	{
		auto variable = constantBufferData.find(variableName);

		if (variable == constantBufferData.end() || buffer == nullptr)
			return;		// not in this constant buffer: nothing to do

		const unsigned int blockOffset = offsetIndex * cbSizeInBytes;
		memcpy(&buffer[blockOffset + variable->second.offset], data, variable->second.size);
	}

	// slide 121: address of the block that is in use
	D3D12_GPU_VIRTUAL_ADDRESS getGPUAddress() const
	{
		return constantBuffer->GetGPUVirtualAddress() + (offsetIndex * cbSizeInBytes);
	}

	// slide 122: very simple ring buffer
	void next()
	{
		offsetIndex++;
		if (offsetIndex >= maxDrawCalls)
		{
			offsetIndex = 0;
		}
	}

	// Does this constant buffer have a variable with this name?
	bool hasVariable(const std::string& variableName) const
	{
		return constantBufferData.find(variableName) != constantBufferData.end();
	}

private:
	void release()
	{
		if (constantBuffer != nullptr)
		{
			constantBuffer->Unmap(0, NULL);
			constantBuffer->Release();
			constantBuffer = nullptr;
			buffer = nullptr;
		}
	}
};

