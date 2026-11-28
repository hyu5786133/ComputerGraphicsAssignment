#pragma once

#include <Windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <string>
#include <fstream>
#include <sstream>

// ---------------------------------------------------------------------------
// Shader (slides 59 - 67)
//
// Reads HLSL from a .txt file (the shaders are kept as plain text on purpose,
// so they can be edited without recompiling the C++), compiles it with
// D3DCompile and keeps the resulting bytecode in an ID3DBlob.
//
// The blob is what the PSO needs: PipelineState.VS / .PS are bytecode blobs.
// ---------------------------------------------------------------------------
class Shader
{
public:
	ID3DBlob* blob = nullptr;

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

	~Shader()
	{
		if (blob != nullptr)
			blob->Release();
	}

	Shader() = default;
	Shader(const Shader&) = delete;
	Shader& operator=(const Shader&) = delete;

	// Movable, so the ShaderManager can keep them in a container
	Shader(Shader&& other) noexcept : blob(other.blob)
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
