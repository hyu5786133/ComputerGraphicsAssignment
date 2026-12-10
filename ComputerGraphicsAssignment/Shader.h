#pragma once

#include <Windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <string>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

#include "ConstantBuffer.h"
#include "Core.h"

// ---------------------------------------------------------------------------
// Shader (slides 59 - 67, 111 - 124)
//
// Reads HLSL from a .txt file (the shaders are kept as plain text on purpose,
// so they can be edited without recompiling the C++), compiles it with
// D3DCompile and keeps the resulting bytecode in an ID3DBlob.
//
// reflect() then asks D3D for the description of the shader's constant
// buffers, which is how the ConstantBuffers are built without any hard coded
// CPU side struct, and apply() binds them to the right root signature slot.
// ---------------------------------------------------------------------------
class Shader
{
public:
	ID3DBlob* blob = nullptr;

	// Constant buffers of this shader, one entry per cbuffer in the HLSL
	std::vector<ConstantBuffer> vsConstantBuffers;
	std::vector<ConstantBuffer> psConstantBuffers;

	// Texture name -> register number (t0, t1, ...), filled in by reflect()
	// (slide 106)
	std::map<std::string, int> textureBindPoints;

	// slide 65: read the file into a string
	static std::string readFile(const std::string& filename)
	{
		std::ifstream file(filename);
		std::stringstream buffer;
		buffer << file.rdbuf();
		return buffer.str();
	}

	// slides 66 - 67: compile, and report the compiler output if it fails
	bool compileFromFile(const std::string& filename, const char* entryPoint, const char* target)
	{
		const std::string source = readFile(filename);

		if (source.empty())
		{
			report("Could not read the shader file: " + filename +
				"\n(the working directory has to be the folder that contains the .txt files)");
			return false;
		}

		// The last parameter receives the compiler's message blob, which is
		// where the useful error text lives when compilation fails.
		ID3DBlob* status = nullptr;
		HRESULT hr = D3DCompile(source.c_str(), source.length(), filename.c_str(),
			nullptr, nullptr, entryPoint, target, 0, 0, &blob, &status);

		if (FAILED(hr))
		{
			std::string message = "Shader compilation failed: " + filename + "\n";
			if (status != nullptr)
				message += static_cast<const char*>(status->GetBufferPointer());

			report(message);

			if (status != nullptr)
				status->Release();
			return false;
		}

		if (status != nullptr)
			status->Release();

		return true;
	}

	// slides 115 - 117: inspect the compiled shader and build a ConstantBuffer
	// for every cbuffer it declares. maxDrawCalls is how deep each ring buffer
	// is (meshes per frame x frames in flight).
	bool reflect(Core* core, unsigned int maxDrawCalls, bool pixelShader, bool requireConstantBuffers = false)
	{
		if (blob == nullptr)
			return false;

		ID3D12ShaderReflection* reflection = nullptr;
		HRESULT hr = D3DReflect(blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&reflection));
		if (FAILED(hr))
		{
			report("D3DReflect failed");
			return false;
		}

		D3D12_SHADER_DESC desc;
		reflection->GetDesc(&desc);

		// slide 106: remember which register each texture is bound to, so that
		// drawing can point the descriptor table at the right slot
		for (UINT i = 0; i < desc.BoundResources; i++)
		{
			D3D12_SHADER_INPUT_BIND_DESC bindDesc;
			reflection->GetResourceBindingDesc(i, &bindDesc);

			if (bindDesc.Type == D3D_SIT_TEXTURE)
			{
				textureBindPoints.insert({ bindDesc.Name, (int)bindDesc.BindPoint });
			}
		}

		for (UINT i = 0; i < desc.ConstantBuffers; i++)
		{
			ID3D12ShaderReflectionConstantBuffer* constantBuffer = reflection->GetConstantBufferByIndex(i);

			D3D12_SHADER_BUFFER_DESC cbDesc;
			constantBuffer->GetDesc(&cbDesc);

			ConstantBuffer buffer;
			buffer.name = cbDesc.Name;

			// slides 116 - 117: one entry per variable, with the offset and
			// size that the shader compiler chose
			for (UINT v = 0; v < cbDesc.Variables; v++)
			{
				ID3D12ShaderReflectionVariable* variable = constantBuffer->GetVariableByIndex(v);

				D3D12_SHADER_VARIABLE_DESC variableDesc;
				variable->GetDesc(&variableDesc);

				ConstantBufferVariable entry;
				entry.offset = variableDesc.StartOffset;
				entry.size = variableDesc.Size;
				buffer.constantBufferData.insert({ variableDesc.Name, entry });
			}

			// cbDesc.Size is the size the shader compiler reports for the
			// whole constant buffer, which is what has to be allocated
			buffer.init(core, cbDesc.Size, maxDrawCalls);

			if (pixelShader)
				psConstantBuffers.push_back(std::move(buffer));
			else
				vsConstantBuffers.push_back(std::move(buffer));
		}

		reflection->Release();

		if (requireConstantBuffers && psConstantBuffers.empty() && vsConstantBuffers.empty())
		{
			report("The shader declares no constant buffers - check the cbuffer in its HLSL");
			return false;
		}

		return true;
	}

	// Write a variable of the named constant buffer. Only the bytes the shader
	// actually uses are copied, so the CPU side does not need to match the
	// padding rules (that is the point of the reflection, slide 124).
	bool update(const std::string& constantBufferName, const std::string& variableName, const void* data)
	{
		for (ConstantBuffer& cb : psConstantBuffers)
		{
			if (cb.name == constantBufferName)
			{
				cb.update(variableName, data);
				return true;
			}
		}
		for (ConstantBuffer& cb : vsConstantBuffers)
		{
			if (cb.name == constantBufferName)
			{
				cb.update(variableName, data);
				return true;
			}
		}
		return false;
	}

	// Point one of the single descriptor tables at a texture in the SRV heap.
	// Root parameter 2 is the albedo slot (t0) and 3 is the normal map (t1),
	// see Core::createRootSignature.
	void bindTexture(Core* core, unsigned int rootParameter, int heapOffset)
	{
		if (heapOffset < 0)
			return;

		core->getCommandList()->SetGraphicsRootDescriptorTable(rootParameter,
			core->srvHeap.getGPUHandle(heapOffset));
	}

	// slide 107: point the descriptor table at the texture that lives in
	// heapOffset, so that it lands on the register the shader reads it from.
	// The table starts at (heapOffset - bindPoint), so table[bindPoint] is the
	// requested texture.
	void updateTexturePS(Core* core, const std::string& name, int heapOffset)
	{
		auto bindPoint = textureBindPoints.find(name);

		if (bindPoint == textureBindPoints.end() || heapOffset < 0)
			return;

		const int tableIndex = heapOffset - bindPoint->second;

		if (tableIndex < 0)
			return;		// the texture sits before the register it would need

		// Root parameter 2 is the albedo descriptor table in
		// Core::createRootSignature
		core->getCommandList()->SetGraphicsRootDescriptorTable(2, core->srvHeap.getGPUHandle(tableIndex));
	}

	// slide 123: bind the constant buffers to the root signature and move the
	// ring buffers on for the next draw call
	void apply(Core* core)
	{
		for (ConstantBuffer& cb : vsConstantBuffers)
		{
			core->getCommandList()->SetGraphicsRootConstantBufferView(0, cb.getGPUAddress());
			cb.next();
		}
		for (ConstantBuffer& cb : psConstantBuffers)
		{
			core->getCommandList()->SetGraphicsRootConstantBufferView(1, cb.getGPUAddress());
			cb.next();
		}
	}

	ConstantBuffer* findConstantBuffer(const std::string& constantBufferName)
	{
		for (ConstantBuffer& cb : psConstantBuffers)
			if (cb.name == constantBufferName)
				return &cb;

		for (ConstantBuffer& cb : vsConstantBuffers)
			if (cb.name == constantBufferName)
				return &cb;

		return nullptr;
	}

	~Shader()
	{
		if (blob != nullptr)
			blob->Release();
	}

	Shader() = default;
	Shader(const Shader&) = delete;
	Shader& operator=(const Shader&) = delete;

	// Movable, so the ShaderManager can keep them in a container
	Shader(Shader&& other) noexcept
		: blob(other.blob)
		, vsConstantBuffers(std::move(other.vsConstantBuffers))
		, psConstantBuffers(std::move(other.psConstantBuffers))
		, textureBindPoints(std::move(other.textureBindPoints))
	{
		other.blob = nullptr;
	}
	Shader& operator=(Shader&& other) noexcept
	{
		if (this != &other)
		{
			if (blob != nullptr)
				blob->Release();
			blob = other.blob;
			vsConstantBuffers = std::move(other.vsConstantBuffers);
			psConstantBuffers = std::move(other.psConstantBuffers);
			textureBindPoints = std::move(other.textureBindPoints);
			other.blob = nullptr;
		}
		return *this;
	}

private:
	// This project has no console window, so errors go to the debugger output
	// and to a message box (see check() in Core.h).
	static void report(const std::string& message)
	{
		OutputDebugStringA(message.c_str());
		OutputDebugStringA("\n");
		MessageBoxA(NULL, message.c_str(), "Shader error", MB_OK | MB_ICONERROR);
	}
};

