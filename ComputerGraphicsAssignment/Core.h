#pragma once

#include <Windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <d3dcompiler.h>
#include <vector>
#include <cstdio>

#include "DescriptorHeap.h"

#pragma comment ( lib , "d3d12.lib" )
#pragma comment ( lib , "dxgi.lib" )
#pragma comment ( lib , "d3dcompiler.lib" )

// Every D3D12 call returns an HRESULT and, unlike OpenGL, it fails silently if
// nobody looks at it. This app has no console window (it is a WinMain app), so
// a failure would otherwise be invisible: report it in the debugger output and
// with a message box, then stop.
inline void check(HRESULT hr, const char* what)
{
	if (FAILED(hr))
	{
		char buffer[256];
		sprintf_s(buffer, "D3D12 call failed: %s (HRESULT 0x%08X)", what, static_cast<unsigned int>(hr));
		OutputDebugStringA(buffer);
		OutputDebugStringA("\n");
		MessageBoxA(NULL, buffer, "Direct3D 12 error", MB_OK | MB_ICONERROR);
		exit(1);
	}
}

// helper class to create a resource barrier to a command list 
// this class has to go before the Core class (slide 127)
class Barrier {
public:
	static void add(ID3D12Resource* res, D3D12_RESOURCE_STATES first, D3D12_RESOURCE_STATES second,
		ID3D12GraphicsCommandList4* commandList) 
	{
		D3D12_RESOURCE_BARRIER rb = {};
		rb.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		rb.Transition.pResource = res;
		rb.Transition.StateBefore = first;
		rb.Transition.StateAfter = second;
		rb.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		commandList -> ResourceBarrier(1, &rb);
	}
};

// GPU Fence class to synchronize the CPU and GPU (slide 131)
class GPUFence {
public:
	ID3D12Fence* fence = nullptr;
	HANDLE eventHandle = NULL;
	UINT64 value = 0;
	
	void create(ID3D12Device5* device) 
	{
		check(device -> CreateFence(value, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "CreateFence");
		eventHandle = CreateEvent(NULL, FALSE, FALSE, NULL);
	}
	void signal(ID3D12CommandQueue* queue) 
	{
		check(queue -> Signal(fence, ++value), "command queue Signal");
	}
	void wait() 
	{
		if (fence -> GetCompletedValue() < value) {
			check(fence -> SetEventOnCompletion(value, eventHandle), "SetEventOnCompletion");
			WaitForSingleObject(eventHandle, INFINITE);
		}
	}
	~GPUFence() {
		if (eventHandle)
			CloseHandle(eventHandle);
		if (fence)
			fence -> Release();
	}
};

class Core
{
public:
	static const int BUFFER_COUNT = 2;

	// How many texture views the SRV heap can hold (slide 31 uses 16384, which
	// is gigabytes of room on paper but only 512KB of descriptors in practice)
	static const int SRV_HEAP_SIZE = 16384;

	IDXGIAdapter1* adapter = nullptr;
	IDXGIAdapter1* adapterf = nullptr;
	std::vector <IDXGIAdapter1*> adapters;
	IDXGIFactory6* factory = nullptr;

	ID3D12Device5* device = nullptr;
	ID3D12CommandQueue* graphicsQueue = nullptr;
	ID3D12CommandQueue* copyQueue = nullptr;
	ID3D12CommandQueue* computeQueue = nullptr;
	IDXGISwapChain3* swapchain = nullptr;

	ID3D12CommandAllocator* graphicsCommandAllocator[2] = { nullptr, nullptr };
	ID3D12GraphicsCommandList4* graphicsCommandList[2] = { nullptr, nullptr };

	// add heap and backbuffer array (slide 115)
	ID3D12DescriptorHeap* backbufferHeap = nullptr;
	ID3D12Resource** backbuffers = nullptr;
	unsigned int renderTargetViewDescriptorSize = 0;

	ID3D12DescriptorHeap* dsvHeap = nullptr;
	ID3D12Resource* dsv = nullptr;
	D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = {};

	// The sun's shadow map: a depth texture rendered from the light, then read
	// by the pixel shader of the main pass
	static const int SHADOW_MAP_SIZE = 2048;
	ID3D12Resource* shadowMap = nullptr;
	D3D12_CPU_DESCRIPTOR_HANDLE shadowDsvHandle = {};
	int shadowSrvOffset = -1;

	// only one root signature is used in this project (slide 68)
	ID3D12RootSignature* rootSignature = nullptr;

	// Heap that holds the shader resource views of every texture (slide 31)
	DescriptorHeap srvHeap;

	// create fences for the graphics queue (slide 132)
	GPUFence graphicsQueueFence[2];

	D3D12_VIEWPORT viewport;
	D3D12_RECT scissorRect;

	int width = 0;
	int height = 0;

	~Core();

	void init(HWND hwnd, int _width, int _height);

	void resetCommandList();
	ID3D12GraphicsCommandList4* getCommandList();
	void runCommandList();

	// Which backbuffer is being rendered this frame. Needed to index the
	// per-frame constant buffer (slide 104).
	unsigned int frameIndex() const { return swapchain->GetCurrentBackBufferIndex(); }

	D3D12_CPU_DESCRIPTOR_HANDLE getBackbufferHandle(unsigned int frameIndex);

	void beginFrame();
	void finishFrame();
	void flushGraphicsQueue();

	// Functionality to set common draw functionality (slide 71)
	void beginRenderPass();

	// Clear only the depth buffer again (used before drawing the first person
	// weapon, so the weapon sorts correctly against itself but not against the
	// level)
	void clearDepth();

	// Renders depth from the light into shadowMap, then puts it back into a
	// shader readable state
	void beginShadowPass();
	void endShadowPass();

	// Copy CPU data into a GPU resource through a staging buffer (slides 8 - 13)
	void uploadResource(ID3D12Resource* dstResource, const void* data, unsigned int size,
		D3D12_RESOURCE_STATES targetState, D3D12_PLACED_SUBRESOURCE_FOOTPRINT* texFootprint = NULL);

private:
	void createFactory();
	void findAdapter();
	void createDevice();
	void createCommandQueues();
	void createSwapchain(HWND hwnd);
	void createCommandLists();
	void createBackbufferViews();
	void createDepthBuffer();
	void createShadowMap();
	void createRootSignature();

};
