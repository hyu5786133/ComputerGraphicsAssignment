#include "Core.h"

void Core::init(HWND hwnd, int _width, int _height)
{
	width = _width;
	height = _height;

#ifdef _DEBUG
	// In debug builds turn on the D3D12 debug layer: it reports every mistake
	// (wrong barriers, invalid views, ...) in the Visual Studio output window
	// instead of silently drawing nothing.
	ID3D12Debug* debugController = nullptr;
	if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController))))
	{
		debugController->EnableDebugLayer();
		debugController->Release();
	}
#endif

	// 1. find the GPU (slides 61 - 62)
	createFactory();
	findAdapter();

	// 2. create the device on that adapter (slide 79)
	createDevice();

	// 3. command queues (slide 80)
	createCommandQueues();

	// 4. swapchain (slides 81 - 82)
	createSwapchain(hwnd);

	// 5. one command allocator + list per frame (slide 90)
	createCommandLists();

	// 6. descriptor heap and render target views for the backbuffers
	//    (slides 115 - 116)
	createBackbufferViews();

	// 7. depth buffer and its view (slides 134 - 138)
	createDepthBuffer();

	// 8. descriptor heap for texture views (slides 23 - 27, 31). Nothing is in
	//    it yet: textures add their views as they load.
	check(srvHeap.init(device, SRV_HEAP_SIZE), "CreateDescriptorHeap (srvHeap)");

	// 8b. the shadow map needs a depth view and a shader resource view, so it is
	// created after the SRV heap
	createShadowMap();

	// 9. root signature (slides 68 - 70); the PSO needs it
	createRootSignature();

	// 10. viewport and scissor rectangle (slide 144)
	viewport.TopLeftX = 0.0f;
	viewport.TopLeftY = 0.0f;
	viewport.Width = (float)width;
	viewport.Height = (float)height;
	viewport.MinDepth = 0.0f;
	viewport.MaxDepth = 1.0f;
	scissorRect.left = 0;
	scissorRect.top = 0;
	scissorRect.right = width;
	scissorRect.bottom = height;

	// 10. Create the fences for the graphics queue (slide 132)
	graphicsQueueFence[0].create(device);
	graphicsQueueFence[1].create(device);
}

void Core::createFactory()
{
	// Component Object Model (COM) is a Microsoft technology that allows software
	// components to communicate with each other. COM is used extensively in Windows
	// programming, especially for creating and using reusable software components.
	// (slide 77)
	check(CreateDXGIFactory(__uuidof(IDXGIFactory6), (void**)&factory), "CreateDXGIFactory");

	// Enumerate adapters (slide 61)
	UINT i = 0;
	while (factory->EnumAdapters1(i, &adapterf) != DXGI_ERROR_NOT_FOUND)
	{
		adapters.push_back(adapterf);
		i++;
	}
}

void Core::findAdapter()
{
	if (adapters.empty())
		check(E_FAIL, "no DXGI adapter found");

	// Find the best adapter: the one with the most dedicated video memory
	// (slide 62)
	long long maxVideoMemory = 0;
	int useAdapterIndex = 0;
	for (int i = 0; i < (int)adapters.size(); i++)
	{
		DXGI_ADAPTER_DESC desc;
		adapters[i]->GetDesc(&desc);
		if ((long long)desc.DedicatedVideoMemory > maxVideoMemory)
		{
			maxVideoMemory = desc.DedicatedVideoMemory;
			useAdapterIndex = i;
		}
	}
	adapter = adapters[useAdapterIndex];

	// Release the adapters we are not going to use
	for (int i = 0; i < (int)adapters.size(); i++)
	{
		if (i != useAdapterIndex)
		{
			adapters[i]->Release();
		}
	}
	adapters.clear();
	adapterf = nullptr;
}

void Core::createDevice()
{
	// Create a DX12 device on Adapter (slide 79).
	// 12_1 is what the lecture asks for; fall back a level at a time so the
	// project still runs on older hardware.
	const D3D_FEATURE_LEVEL levels[] = {
		D3D_FEATURE_LEVEL_12_1,
		D3D_FEATURE_LEVEL_12_0,
		D3D_FEATURE_LEVEL_11_0
	};

	HRESULT hr = E_FAIL;
	for (D3D_FEATURE_LEVEL level : levels)
	{
		hr = D3D12CreateDevice(adapter, level, IID_PPV_ARGS(&device));
		if (SUCCEEDED(hr))
			break;
	}
	check(hr, "D3D12CreateDevice");
}

void Core::createCommandQueues()
{
	D3D12_COMMAND_QUEUE_DESC graphicsQueueDesc = {};
	graphicsQueueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
	check(device->CreateCommandQueue(&graphicsQueueDesc, IID_PPV_ARGS(&graphicsQueue)), "Create graphics queue");
	
	D3D12_COMMAND_QUEUE_DESC copyQueueDesc = {};
	copyQueueDesc.Type = D3D12_COMMAND_LIST_TYPE_COPY;
	check(device->CreateCommandQueue(&copyQueueDesc, IID_PPV_ARGS(&copyQueue)), "Create copy queue");
	
	D3D12_COMMAND_QUEUE_DESC computeQueueDesc = {};
	computeQueueDesc.Type = D3D12_COMMAND_LIST_TYPE_COMPUTE;
	check(device->CreateCommandQueue(&computeQueueDesc, IID_PPV_ARGS(&computeQueue)), "Create compute queue");
}

void Core::createSwapchain(HWND hwnd)
{
	// Double-buffering: Two buffers, one displayed while
	// the other is rendered (slides 66 - 70)
	DXGI_SWAP_CHAIN_DESC1 scDesc = {};
	scDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	scDesc.Width = width;
	scDesc.Height = height;
	scDesc.SampleDesc.Count = 1; // MSAA here
	scDesc.SampleDesc.Quality = 0;
	scDesc.BufferCount = BUFFER_COUNT;
	scDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
	scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;

	IDXGISwapChain1* swapChain1;
	check(factory->CreateSwapChainForHwnd(graphicsQueue, hwnd, &scDesc, NULL, NULL, &swapChain1),
		"CreateSwapChainForHwnd");
	check(swapChain1->QueryInterface(&swapchain), "QueryInterface IDXGISwapChain3");
	swapChain1->Release();
}

void Core::createCommandLists()
{
	for (int i = 0; i < BUFFER_COUNT; i++)
	{
		check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
			IID_PPV_ARGS(&graphicsCommandAllocator[i])), "CreateCommandAllocator");
		check(device->CreateCommandList1(0, D3D12_COMMAND_LIST_TYPE_DIRECT, D3D12_COMMAND_LIST_FLAG_NONE,
			IID_PPV_ARGS(&graphicsCommandList[i])), "CreateCommandList");
	}
}

void Core::createBackbufferViews()
{
	// create descriptor heap for backbuffers (slide 115)
	D3D12_DESCRIPTOR_HEAP_DESC renderTargetViewHeapDesc = {};
	renderTargetViewHeapDesc.NumDescriptors = BUFFER_COUNT;
	renderTargetViewHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
	renderTargetViewHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
	check(device->CreateDescriptorHeap(&renderTargetViewHeapDesc, IID_PPV_ARGS(&backbufferHeap)),
		"CreateDescriptorHeap (RTV)");

	// allocate memory for Backbuffer array (slide 116)
	backbuffers = new ID3D12Resource*[BUFFER_COUNT];

	// get backbuffers and create render target views on heap (slide 116)
	D3D12_CPU_DESCRIPTOR_HANDLE renderTargetViewHandle = backbufferHeap->GetCPUDescriptorHandleForHeapStart();
	renderTargetViewDescriptorSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	for (unsigned int i = 0; i < BUFFER_COUNT; i++)
	{
		check(swapchain->GetBuffer(i, IID_PPV_ARGS(&backbuffers[i])), "SwapChain GetBuffer");

		// The view format has to match the swapchain format. The slide uses
		// R8G8B8A8_UNORM_SRGB here, which only works if the swapchain itself
		// was created as a TYPELESS format - with a UNORM swapchain the view
		// must be UNORM too.
		D3D12_RENDER_TARGET_VIEW_DESC rtvDesc = {};
		rtvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
		device->CreateRenderTargetView(backbuffers[i], &rtvDesc, renderTargetViewHandle);
		renderTargetViewHandle.ptr += renderTargetViewDescriptorSize;
	}
}

void Core::createDepthBuffer()
{
	// create descriptor heap (slide 134)
	D3D12_DESCRIPTOR_HEAP_DESC dsvHeapDesc = {};
	dsvHeapDesc.NumDescriptors = 2;	// the camera depth buffer and the shadow map
	dsvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
	dsvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
	check(device->CreateDescriptorHeap(&dsvHeapDesc, IID_PPV_ARGS(&dsvHeap)), "CreateDescriptorHeap (DSV)");
	dsvHandle = dsvHeap->GetCPUDescriptorHandleForHeapStart();

	// create depth buffer (slide 135)	
	D3D12_DEPTH_STENCIL_VIEW_DESC depthStencilDesc = {};
	depthStencilDesc.Format = DXGI_FORMAT_D32_FLOAT;
	depthStencilDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
	depthStencilDesc.Flags = D3D12_DSV_FLAG_NONE;
	
	D3D12_CLEAR_VALUE depthClearValue = {};
	depthClearValue.Format = DXGI_FORMAT_D32_FLOAT;
	depthClearValue.DepthStencil.Depth = 1.0f;
	depthClearValue.DepthStencil.Stencil = 0;
	
	// Specify which type of memory to allocate
	// Depth Buffer: want fast on chip memory (slide 136)
	D3D12_HEAP_PROPERTIES heapprops = {};
	heapprops.Type = D3D12_HEAP_TYPE_DEFAULT;
	heapprops.CreationNodeMask = 1;
	heapprops.VisibleNodeMask = 1;
	
	// Specify resource information (slide 137)
	D3D12_RESOURCE_DESC dsvDesc = {};
	dsvDesc.Format = DXGI_FORMAT_D32_FLOAT;
	dsvDesc.Width = width;
	dsvDesc.Height = height;
	dsvDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	dsvDesc.DepthOrArraySize = 1;
	dsvDesc.MipLevels = 1;
	dsvDesc.SampleDesc.Count = 1;
	dsvDesc.SampleDesc.Quality = 0;
	dsvDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
	dsvDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

	// Allocate memory for Resource and create the DepthStencilView on the heap
	// (slide 138)
	check(device->CreateCommittedResource(&heapprops, D3D12_HEAP_FLAG_NONE, &dsvDesc,
		D3D12_RESOURCE_STATE_DEPTH_WRITE, &depthClearValue, IID_PPV_ARGS(&dsv)),
		"CreateCommittedResource (depth)");
	device->CreateDepthStencilView(dsv, &depthStencilDesc, dsvHandle);
}

void Core::createRootSignature()
{
	// Root signature:
	//   index 0 -> vertex shader  constant buffer b0
	//   index 1 -> pixel shader   constant buffer b0
	//   index 2 -> pixel shader   descriptor table of textures t0 - t7
	// (slides 68 - 70, 28 - 30)
	std::vector<D3D12_ROOT_PARAMETER> parameters;

	D3D12_ROOT_PARAMETER rootParameterCBVS;
	rootParameterCBVS.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameterCBVS.Descriptor.ShaderRegister = 0;	// register(b0)
	rootParameterCBVS.Descriptor.RegisterSpace = 0;
	rootParameterCBVS.ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
	parameters.push_back(rootParameterCBVS);

	D3D12_ROOT_PARAMETER rootParameterCBPS;
	rootParameterCBPS.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameterCBPS.Descriptor.ShaderRegister = 0;	// register(b0)
	rootParameterCBPS.Descriptor.RegisterSpace = 0;
	rootParameterCBPS.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	parameters.push_back(rootParameterCBPS);

	// Textures: one single descriptor table per material slot, t0 = albedo and
	// t1 = normal map (slides 28 - 30 use one 8 descriptor range instead).
	//
	// One table per slot is used because textures live in a cache: the albedo
	// and the normal map of a mesh are loaded at different times, so their
	// descriptors are not next to each other in the heap, and a single range
	// covering t0 - t7 would not find them.
	D3D12_DESCRIPTOR_RANGE srvRangeAlbedo = {};
	srvRangeAlbedo.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
	srvRangeAlbedo.NumDescriptors = 1;
	srvRangeAlbedo.BaseShaderRegister = 0;		// t0
	srvRangeAlbedo.RegisterSpace = 0;
	srvRangeAlbedo.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

	D3D12_ROOT_PARAMETER rootParameterAlbedo = {};
	rootParameterAlbedo.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	rootParameterAlbedo.DescriptorTable.NumDescriptorRanges = 1;
	rootParameterAlbedo.DescriptorTable.pDescriptorRanges = &srvRangeAlbedo;
	rootParameterAlbedo.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	parameters.push_back(rootParameterAlbedo);

	D3D12_DESCRIPTOR_RANGE srvRangeNormal = {};
	srvRangeNormal.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
	srvRangeNormal.NumDescriptors = 1;
	srvRangeNormal.BaseShaderRegister = 1;		// t1
	srvRangeNormal.RegisterSpace = 0;
	srvRangeNormal.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

	D3D12_ROOT_PARAMETER rootParameterNormal = {};
	rootParameterNormal.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	rootParameterNormal.DescriptorTable.NumDescriptorRanges = 1;
	rootParameterNormal.DescriptorTable.pDescriptorRanges = &srvRangeNormal;
	rootParameterNormal.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	parameters.push_back(rootParameterNormal);

	D3D12_DESCRIPTOR_RANGE srvRangeShadow = {};
	srvRangeShadow.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
	srvRangeShadow.NumDescriptors = 1;
	srvRangeShadow.BaseShaderRegister = 2;		// t2: the shadow map
	srvRangeShadow.RegisterSpace = 0;
	srvRangeShadow.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

	D3D12_ROOT_PARAMETER rootParameterShadow = {};
	rootParameterShadow.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	rootParameterShadow.DescriptorTable.NumDescriptorRanges = 1;
	rootParameterShadow.DescriptorTable.pDescriptorRanges = &srvRangeShadow;
	rootParameterShadow.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	parameters.push_back(rootParameterShadow);


	// slide 29: one static sampler at s0, linear filtering with wrapping
	D3D12_STATIC_SAMPLER_DESC staticSampler = {};
	staticSampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
	staticSampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	staticSampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	staticSampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	staticSampler.MipLODBias = 0;
	staticSampler.MaxAnisotropy = 1;
	staticSampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
	staticSampler.BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_BLACK;
	staticSampler.MinLOD = 0.0f;
	staticSampler.MaxLOD = D3D12_FLOAT32_MAX;
	staticSampler.ShaderRegister = 0;	// register(s0)
	staticSampler.RegisterSpace = 0;
	staticSampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

	// The shadow map is sampled with clamping, so a lookup outside it does not
	// wrap around to the other side of the level
	D3D12_STATIC_SAMPLER_DESC shadowSampler = staticSampler;
	shadowSampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
	shadowSampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
	shadowSampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
	shadowSampler.ShaderRegister = 1;	// register(s1)

	// Update Root Signature Description (slides 30, 103)
	D3D12_ROOT_SIGNATURE_DESC desc = {};
	desc.NumParameters = (UINT)parameters.size();
	desc.pParameters = &parameters[0];
	D3D12_STATIC_SAMPLER_DESC samplers[2] = { staticSampler, shadowSampler };
	desc.NumStaticSamplers = 2;
	desc.pStaticSamplers = samplers;
	desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

	ID3DBlob* serialized = nullptr;
	ID3DBlob* error = nullptr;
	HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &error);
	if (FAILED(hr))
	{
		if (error != nullptr)
			OutputDebugStringA(static_cast<const char*>(error->GetBufferPointer()));
		check(hr, "D3D12SerializeRootSignature");
	}

	check(device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(),
		IID_PPV_ARGS(&rootSignature)), "CreateRootSignature");

	serialized->Release();
	if (error != nullptr)
		error->Release();
}

void Core::createShadowMap()
{
	// A typeless depth resource: a DSV as D32_FLOAT to render into, and an SRV
	// as R32_FLOAT so the pixel shader can compare against it
	D3D12_HEAP_PROPERTIES heapProperties = {};
	heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;

	D3D12_RESOURCE_DESC desc = {};
	desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	desc.Alignment = 0;
	desc.Width = SHADOW_MAP_SIZE;
	desc.Height = SHADOW_MAP_SIZE;
	desc.DepthOrArraySize = 1;
	desc.MipLevels = 1;
	desc.Format = DXGI_FORMAT_R32_TYPELESS;
	desc.SampleDesc.Count = 1;
	desc.SampleDesc.Quality = 0;
	desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
	desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

	D3D12_CLEAR_VALUE clearValue = {};
	clearValue.Format = DXGI_FORMAT_D32_FLOAT;
	clearValue.DepthStencil.Depth = 1.0f;
	clearValue.DepthStencil.Stencil = 0;

	check(device->CreateCommittedResource(&heapProperties, D3D12_HEAP_FLAG_NONE, &desc,
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &clearValue,
		IID_PPV_ARGS(&shadowMap)), "CreateCommittedResource (shadow map)");

	// the depth view is the second descriptor in the DSV heap
	shadowDsvHandle = dsvHeap->GetCPUDescriptorHandleForHeapStart();
	const UINT dsvIncrement = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
	shadowDsvHandle.ptr += dsvIncrement;

	D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
	dsvDesc.Format = DXGI_FORMAT_D32_FLOAT;
	dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
	dsvDesc.Flags = D3D12_DSV_FLAG_NONE;
	device->CreateDepthStencilView(shadowMap, &dsvDesc, shadowDsvHandle);

	// and a shader resource view for the same texture
	const D3D12_CPU_DESCRIPTOR_HANDLE srvHandle = srvHeap.getNextCPUHandle();
	shadowSrvOffset = (int)srvHeap.used - 1;

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
	srvDesc.Format = DXGI_FORMAT_R32_FLOAT;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc.Texture2D.MipLevels = 1;
	device->CreateShaderResourceView(shadowMap, &srvDesc, srvHandle);
}

void Core::beginShadowPass()
{
	ID3D12GraphicsCommandList4* commandList = getCommandList();

	Barrier::add(shadowMap, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
		D3D12_RESOURCE_STATE_DEPTH_WRITE, commandList);

	commandList->ClearDepthStencilView(shadowDsvHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, NULL);
	commandList->OMSetRenderTargets(0, nullptr, FALSE, &shadowDsvHandle);

	D3D12_VIEWPORT shadowViewport = {};
	shadowViewport.TopLeftX = 0.0f;
	shadowViewport.TopLeftY = 0.0f;
	shadowViewport.Width = (float)SHADOW_MAP_SIZE;
	shadowViewport.Height = (float)SHADOW_MAP_SIZE;
	shadowViewport.MinDepth = 0.0f;
	shadowViewport.MaxDepth = 1.0f;
	commandList->RSSetViewports(1, &shadowViewport);

	D3D12_RECT shadowScissor = {};
	shadowScissor.left = 0;
	shadowScissor.top = 0;
	shadowScissor.right = SHADOW_MAP_SIZE;
	shadowScissor.bottom = SHADOW_MAP_SIZE;
	commandList->RSSetScissorRects(1, &shadowScissor);

	commandList->SetGraphicsRootSignature(rootSignature);
	commandList->SetDescriptorHeaps(1, &srvHeap.heap);
}

void Core::endShadowPass()
{
	Barrier::add(shadowMap, D3D12_RESOURCE_STATE_DEPTH_WRITE,
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, getCommandList());

	// back to the window for the main pass
	ID3D12GraphicsCommandList4* commandList = getCommandList();
	const D3D12_CPU_DESCRIPTOR_HANDLE backbuffer = getBackbufferHandle(frameIndex());
	commandList->OMSetRenderTargets(1, &backbuffer, FALSE, &dsvHandle);
	commandList->RSSetViewports(1, &viewport);
	commandList->RSSetScissorRects(1, &scissorRect);
}

void Core::uploadResource(ID3D12Resource* dstResource, const void* data, unsigned int size,
	D3D12_RESOURCE_STATES targetState, D3D12_PLACED_SUBRESOURCE_FOOTPRINT* texFootprint)
{
	// 1. allocate the staging buffer in the upload heap: CPU visible, so it
	//    can be written directly (slides 9 - 10)
	D3D12_HEAP_PROPERTIES heapProps = {};
	heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;
	heapProps.CreationNodeMask = 1;
	heapProps.VisibleNodeMask = 1;

	D3D12_RESOURCE_DESC bufferDesc = {};
	bufferDesc.Width = size;
	bufferDesc.Height = 1;
	bufferDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	bufferDesc.DepthOrArraySize = 1;
	bufferDesc.MipLevels = 1;
	bufferDesc.SampleDesc.Count = 1;
	bufferDesc.SampleDesc.Quality = 0;
	bufferDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
	bufferDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

	ID3D12Resource* uploadBuffer = nullptr;
	check(device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &bufferDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ, NULL, IID_PPV_ARGS(&uploadBuffer)),
		"CreateCommittedResource (upload heap)");

	// 2. map it, copy the data, unmap (slide 10)
	void* mappedData = nullptr;
	check(uploadBuffer->Map(0, NULL, &mappedData), "Map upload buffer");
	memcpy(mappedData, data, size);
	uploadBuffer->Unmap(0, NULL);

	// 3. record the copy on the command list (slides 11 - 12)
	resetCommandList();

	if (texFootprint != NULL)
	{
		D3D12_TEXTURE_COPY_LOCATION src = {};
		src.pResource = uploadBuffer;
		src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
		src.PlacedFootprint = *texFootprint;

		D3D12_TEXTURE_COPY_LOCATION dst = {};
		dst.pResource = dstResource;
		dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
		dst.SubresourceIndex = 0;

		getCommandList()->CopyTextureRegion(&dst, 0, 0, 0, &src, NULL);
	}
	else
	{
		getCommandList()->CopyBufferRegion(dstResource, 0, uploadBuffer, 0, size);
	}

	// 4. move the resource to the state it will be used in, run the copy, wait
	//    for it to finish and free the staging buffer (slide 13)
	Barrier::add(dstResource, D3D12_RESOURCE_STATE_COPY_DEST, targetState, getCommandList());
	runCommandList();
	flushGraphicsQueue();
	uploadBuffer->Release();
}

void Core::resetCommandList()
{
	unsigned int frameIndex = swapchain -> GetCurrentBackBufferIndex();
	graphicsCommandAllocator[frameIndex] -> Reset();
	graphicsCommandList[frameIndex] -> Reset(graphicsCommandAllocator[frameIndex], NULL);
}

ID3D12GraphicsCommandList4* Core::getCommandList()
{
	unsigned int frameIndex = swapchain -> GetCurrentBackBufferIndex();
	return graphicsCommandList[frameIndex];
}

void Core::runCommandList()
{
	ID3D12GraphicsCommandList4* commandList = getCommandList();
	commandList -> Close();
	ID3D12CommandList* lists[] = { commandList };
	graphicsQueue -> ExecuteCommandLists(1, lists);
}

D3D12_CPU_DESCRIPTOR_HANDLE Core::getBackbufferHandle(unsigned int frameIndex)
{
	// Find the RenderTargetView at index (slide 148): start at the beginning of
	// the heap and step forward by the descriptor size.
	D3D12_CPU_DESCRIPTOR_HANDLE renderTargetViewHandle = backbufferHeap->GetCPUDescriptorHandleForHeapStart();
	renderTargetViewHandle.ptr += frameIndex * renderTargetViewDescriptorSize;
	return renderTargetViewHandle;
}

void Core::beginFrame()
{
	// Get the backbuffer to draw to (slide 147)
	unsigned int frameIndex = swapchain->GetCurrentBackBufferIndex();

	// Wait for previous commands to finish: ensures the GPU has finished (and
	// presented) this backbuffer before we overwrite it (slide 147)
	graphicsQueueFence[frameIndex].wait();

	resetCommandList();

	ID3D12GraphicsCommandList4* commandList = getCommandList();

	// Transition the backbuffer from PRESENT to RENDER_TARGET (slide 149)
	Barrier::add(backbuffers[frameIndex], D3D12_RESOURCE_STATE_PRESENT,
		D3D12_RESOURCE_STATE_RENDER_TARGET, commandList);

	// Bind the render target and the depth buffer (slide 149)
	D3D12_CPU_DESCRIPTOR_HANDLE renderTargetViewHandle = getBackbufferHandle(frameIndex);
	commandList->OMSetRenderTargets(1, &renderTargetViewHandle, FALSE, &dsvHandle);

	// Clear the backbuffer and the depth buffer (slide 149)
	float color[4];
	color[0] = 0.0f;
	color[1] = 0.0f;
	color[2] = 1.0f;
	color[3] = 1.0f;
	commandList->ClearRenderTargetView(renderTargetViewHandle, color, 0, NULL);
	commandList->ClearDepthStencilView(dsvHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, NULL);
}

void Core::beginRenderPass()
{
	// Functionality to set common draw functionality (slide 71)
	getCommandList()->RSSetViewports(1, &viewport);
	getCommandList()->RSSetScissorRects(1, &scissorRect);
	getCommandList()->SetGraphicsRootSignature(rootSignature);

	// slide 31: the SRV heap has to be bound before any descriptor table is
	// used, so it is done once here with the rest of the per frame setup
	ID3D12DescriptorHeap* heaps[] = { srvHeap.heap };
	getCommandList()->SetDescriptorHeaps(1, heaps);
}

void Core::clearDepth()
{
	getCommandList()->ClearDepthStencilView(dsvHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, NULL);
}

void Core::finishFrame()
{
	unsigned int frameIndex = swapchain->GetCurrentBackBufferIndex();

	// Transition the backbuffer to PRESENT (slide 151)
	Barrier::add(backbuffers[frameIndex], D3D12_RESOURCE_STATE_RENDER_TARGET,
		D3D12_RESOURCE_STATE_PRESENT, getCommandList());

	// Run the command lists
	runCommandList();

	// Insert the fence value into the queue so that the CPU can wait for this
	// frame later - ensures frame N is finished before N+2 (slide 151)
	graphicsQueueFence[frameIndex].signal(graphicsQueue);

	// Present to screen, synchronised with the refresh rate
	check(swapchain->Present(1, 0), "SwapChain Present");
}

void Core::flushGraphicsQueue()
{
	graphicsQueueFence[0].signal(graphicsQueue);
	graphicsQueueFence[0].wait();
}

Core::~Core()
{
	// Make sure the GPU is done with everything before the objects go away
	if (graphicsQueue)
	{
		graphicsQueueFence[0].signal(graphicsQueue);
		graphicsQueueFence[0].wait();
	}

	if (backbuffers)
	{
		for (int i = 0; i < BUFFER_COUNT; i++)
		{
			if (backbuffers[i])
				backbuffers[i]->Release();
		}
		delete[] backbuffers;
		backbuffers = nullptr;
	}

	for (int i = 0; i < BUFFER_COUNT; i++)
	{
		if (graphicsCommandList[i])
			graphicsCommandList[i]->Release();
		if (graphicsCommandAllocator[i])
			graphicsCommandAllocator[i]->Release();
	}

	if (dsv) dsv->Release();
	if (dsvHeap) dsvHeap->Release();
	if (rootSignature) rootSignature->Release();
	if (backbufferHeap) backbufferHeap->Release();
	if (swapchain) swapchain->Release();
	if (computeQueue) computeQueue->Release();
	if (copyQueue) copyQueue->Release();
	if (graphicsQueue) graphicsQueue->Release();
	if (device) device->Release();
	if (adapter) adapter->Release();
	if (factory) factory->Release();
}



