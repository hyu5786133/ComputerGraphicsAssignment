#pragma once

#include <Windows.h>
#include <d3d12.h>
#include <string>
#include <unordered_map>

#include "Core.h"

// ---------------------------------------------------------------------------
// PSOManager (slides 72 - 90)
//
// A pipeline state object freezes the whole fixed function configuration
// (shaders, vertex layout, root signature, rasteriser / depth / blend state).
// They are immutable, so they are created once and then bound by name.
// ---------------------------------------------------------------------------
class PSOManager
{
public:
	std::unordered_map <std::string, ID3D12PipelineState*> psos;

	// depthOnly builds a pipeline with no render target at all, for the shadow
	// pass: only the depth buffer is bound, so the pixel shader is optional
	void createPSO(Core* core, std::string name, ID3DBlob* vs, ID3DBlob* ps, D3D12_INPUT_LAYOUT_DESC layout,
		bool depthEnable = true, D3D12_CULL_MODE cullMode = D3D12_CULL_MODE_NONE, bool blendEnable = false,
		bool depthOnly = false)
	{
		if (psos.find(name) != psos.end())
		{
			return;
		}

		// Configure GPU pipeline with shaders, layout and Root Signature (slide 80)
		D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};
		desc.InputLayout = layout;
		desc.pRootSignature = core->rootSignature;
		desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };

		if (ps != nullptr)
			desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };

		// Rasterizer State - Responsible for configuring the rasterizer (slide 81)
		D3D12_RASTERIZER_DESC rasterDesc = {};
		rasterDesc.FillMode = D3D12_FILL_MODE_SOLID;
		rasterDesc.CullMode = cullMode;
		rasterDesc.FrontCounterClockwise = FALSE;
		// A depth only pass is a shadow map: push the depth away from the light a
		// little, scaled by how steeply the surface faces it, so a lit surface does
		// not shadow itself
		rasterDesc.DepthBias = depthOnly ? 1500 : D3D12_DEFAULT_DEPTH_BIAS;
		rasterDesc.DepthBiasClamp = D3D12_DEFAULT_DEPTH_BIAS_CLAMP;
		rasterDesc.SlopeScaledDepthBias = depthOnly ? 2.5f : D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS;
		rasterDesc.DepthClipEnable = TRUE;
		rasterDesc.MultisampleEnable = FALSE;
		rasterDesc.AntialiasedLineEnable = FALSE;
		rasterDesc.ForcedSampleCount = 0;
		rasterDesc.ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;
		desc.RasterizerState = rasterDesc;

		// Depth Stencil State - Responsible for configuring the depth buffer (slide 82)
		// The skybox turns depth off: it is drawn first and everything else
		// draws over it, so it does not need to be tested or written
		D3D12_DEPTH_STENCIL_DESC depthStencilDesc = {};
		depthStencilDesc.DepthEnable = depthEnable ? TRUE : FALSE;
		depthStencilDesc.DepthWriteMask = depthEnable ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
		depthStencilDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
		depthStencilDesc.StencilEnable = FALSE;
		desc.DepthStencilState = depthStencilDesc;

		// Blend State (slide 87). Off for the level, which just overwrites the
		// render target; on for the HUD, which is drawn over the scene with
		// alpha blending.
		D3D12_BLEND_DESC blendDesc = {};
		blendDesc.AlphaToCoverageEnable = FALSE;
		blendDesc.IndependentBlendEnable = FALSE;
		const D3D12_RENDER_TARGET_BLEND_DESC defaultRenderTargetBlend = {
			blendEnable ? TRUE : FALSE, FALSE,
			blendEnable ? D3D12_BLEND_SRC_ALPHA : D3D12_BLEND_ONE,
			blendEnable ? D3D12_BLEND_INV_SRC_ALPHA : D3D12_BLEND_ZERO,
			D3D12_BLEND_OP_ADD,
			blendEnable ? D3D12_BLEND_ONE : D3D12_BLEND_ONE,
			blendEnable ? D3D12_BLEND_INV_SRC_ALPHA : D3D12_BLEND_ZERO,
			D3D12_BLEND_OP_ADD,
			D3D12_LOGIC_OP_NOOP,
			D3D12_COLOR_WRITE_ENABLE_ALL
		};
		for (int i = 0; i < D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT; i++)
		{
			blendDesc.RenderTarget[i] = defaultRenderTargetBlend;
		}
		desc.BlendState = blendDesc;

		// Render Target State + Topology (slide 88)
		desc.SampleMask = UINT_MAX;
		desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		desc.NumRenderTargets = depthOnly ? 0 : 1;
		// Must match the format the render target view was created with (the
		// swapchain is R8G8B8A8_UNORM), otherwise binding the PSO is invalid.
		desc.RTVFormats[0] = depthOnly ? DXGI_FORMAT_UNKNOWN : DXGI_FORMAT_R8G8B8A8_UNORM;
		desc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
		desc.SampleDesc.Count = 1;
		desc.SampleDesc.Quality = 0;

		// Create Pipeline State Object and insert into map (slide 89)
		ID3D12PipelineState* pso = nullptr;
		check(core->device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pso)),
			"CreateGraphicsPipelineState");
		psos.insert({ name, pso });
	}

	// Add functionality to bind based on name (slide 89)
	void bind(Core* core, std::string name)
	{
		auto pso = psos.find(name);
		if (pso == psos.end())
			return;

		core->getCommandList()->SetPipelineState(pso->second);
	}

	~PSOManager()
	{
		for (auto& pso : psos)
		{
			if (pso.second != nullptr)
				pso.second->Release();
		}
	}
};

