#pragma once

#include <Windows.h>
#include <d3d12.h>

// ---------------------------------------------------------------------------
// DescriptorHeap (slides 23 - 27, 31)
//
// A heap full of descriptor slots. Textures put a shader resource view in it,
// and the heap is bound to the command list once per frame, so that the shader
// can be pointed at a texture by descriptor table.
//
// Slots are handed out in order: getNextCPUHandle() gives the next free slot
// (for creating a view) and the index of that slot (used - 1) is what the draw
// code needs to point the root signature at it.
// ---------------------------------------------------------------------------
class DescriptorHeap
{
public:
	ID3D12DescriptorHeap* heap = nullptr;

	// cpuHandle walks through the heap as slots are used; gpuHandle stays at
	// the start, because a descriptor table is addressed relative to it
	D3D12_CPU_DESCRIPTOR_HANDLE cpuHandle = {};
	D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle = {};
	unsigned int incrementSize = 0;
	int used = 0;
	int size = 0;

	DescriptorHeap() = default;
	DescriptorHeap(const DescriptorHeap&) = delete;
	DescriptorHeap& operator=(const DescriptorHeap&) = delete;

	~DescriptorHeap()
	{
		if (heap != nullptr)
			heap->Release();
	}

	// slide 26: one shader visible heap of CBV/SRV/UAV slots
	HRESULT init(ID3D12Device5* device, int num)
	{
		size = num;

		D3D12_DESCRIPTOR_HEAP_DESC uavCbvHeapDesc = {};
		uavCbvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
		uavCbvHeapDesc.NumDescriptors = num;
		uavCbvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;

		HRESULT hr = device->CreateDescriptorHeap(&uavCbvHeapDesc, IID_PPV_ARGS(&heap));
		if (FAILED(hr))
			return hr;

		cpuHandle = heap->GetCPUDescriptorHandleForHeapStart();
		gpuHandle = heap->GetGPUDescriptorHandleForHeapStart();
		incrementSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
		used = 0;

		return S_OK;
	}

	// slide 27: get and increment the index into the heap
	D3D12_CPU_DESCRIPTOR_HANDLE getNextCPUHandle()
	{
		if (used > 0)
		{
			cpuHandle.ptr += incrementSize;
		}
		used++;
		return cpuHandle;
	}

	// The GPU handle of a slot, for SetGraphicsRootDescriptorTable
	D3D12_GPU_DESCRIPTOR_HANDLE getGPUHandle(int index) const
	{
		D3D12_GPU_DESCRIPTOR_HANDLE handle = gpuHandle;
		handle.ptr += (UINT64)index * (UINT64)incrementSize;
		return handle;
	}
};
