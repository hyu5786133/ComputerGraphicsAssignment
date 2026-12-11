#pragma once

#include <Windows.h>
#include <d3d12.h>
#include <vector>
#include <cstring>

#include "Core.h"
#include "Math.h"

// ---------------------------------------------------------------------------
// Mesh (slides 8 - 16)
//
// A general mesh: a vertex buffer + an index buffer, both in GPU memory.
// STATIC_VERTEX matches the layout that the mesh shader expects
// (POSITION / NORMAL / TANGENT / TEXCOORD).
// ---------------------------------------------------------------------------
struct STATIC_VERTEX
{
	Vec3 pos;
	Vec3 normal;
	Vec4 tangent;
	float tu;
	float tv;
};

struct ANIMATED_VERTEX
{
	Vec3 pos;
	Vec3 normal;
	Vec4 tangent;
	float tu;
	float tv;
	unsigned int bonesIDs[4];
	float boneWeights[4];
};

// The input layout for STATIC_VERTEX (slides 10 - 11). It is cached because a
// layout never changes.
class VertexLayoutCache
{
public:
	static const D3D12_INPUT_LAYOUT_DESC& getStaticLayout()
	{
		static const D3D12_INPUT_ELEMENT_DESC inputLayoutStatic[] = {
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		};
		static const D3D12_INPUT_LAYOUT_DESC desc = { inputLayoutStatic, 4 };
		return desc;
	}

	// layout for ANIMATED_VERTEX (Animation slide 46).
	static const D3D12_INPUT_LAYOUT_DESC& getAnimatedLayout() {
		static const D3D12_INPUT_ELEMENT_DESC inputLayoutAnimated[] = {
			{ "POSITION" , 0, DXGI_FORMAT_R32G32B32_FLOAT , 0, D3D12_APPEND_ALIGNED_ELEMENT ,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA , 0 },
			{ "NORMAL" , 0, DXGI_FORMAT_R32G32B32_FLOAT , 0, D3D12_APPEND_ALIGNED_ELEMENT ,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA , 0 },
			{ "TANGENT" , 0, DXGI_FORMAT_R32G32B32A32_FLOAT , 0, D3D12_APPEND_ALIGNED_ELEMENT ,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA , 0 },
			{ "TEXCOORD" , 0, DXGI_FORMAT_R32G32_FLOAT , 0, D3D12_APPEND_ALIGNED_ELEMENT ,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA , 0 },
			{ "BONEIDS" , 0, DXGI_FORMAT_R32G32B32A32_UINT , 0, D3D12_APPEND_ALIGNED_ELEMENT ,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA , 0 },
			{ "BONEWEIGHTS" , 0, DXGI_FORMAT_R32G32B32A32_FLOAT , 0, D3D12_APPEND_ALIGNED_ELEMENT ,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA , 0 },
		};
		static const D3D12_INPUT_LAYOUT_DESC desc = { inputLayoutAnimated , 6 };
		return desc;
	}
};

class GeneralMesh
{
public:
	ID3D12Resource* vertexBuffer = nullptr;
	ID3D12Resource* indexBuffer = nullptr;
	D3D12_VERTEX_BUFFER_VIEW vbView = {};
	D3D12_INDEX_BUFFER_VIEW ibView = {};
	D3D12_INPUT_LAYOUT_DESC inputLayoutDesc = {};
	unsigned int numMeshIndices = 0;

	GeneralMesh() = default;
	GeneralMesh(const GeneralMesh&) = delete;
	GeneralMesh& operator=(const GeneralMesh&) = delete;

	// Movable, so a set of them can live in a std::vector
	GeneralMesh(GeneralMesh&& other) noexcept
	{
		*this = std::move(other);
	}

	GeneralMesh& operator=(GeneralMesh&& other) noexcept
	{
		if (this != &other)
		{
			if (vertexBuffer != nullptr)
				vertexBuffer->Release();
			if (indexBuffer != nullptr)
				indexBuffer->Release();

			vertexBuffer = other.vertexBuffer;
			indexBuffer = other.indexBuffer;
			vbView = other.vbView;
			ibView = other.ibView;
			inputLayoutDesc = other.inputLayoutDesc;
			numMeshIndices = other.numMeshIndices;

			other.vertexBuffer = nullptr;
			other.indexBuffer = nullptr;
			other.numMeshIndices = 0;
		}
		return *this;
	}

	~GeneralMesh()
	{
		if (vertexBuffer != nullptr)
			vertexBuffer->Release();
		if (indexBuffer != nullptr)
			indexBuffer->Release();
	}

	void init(Core* core, void* vertices, int vertexSizeInBytes, int numVertices,
		unsigned int* indices, int numIndices)
	{
		D3D12_HEAP_PROPERTIES heapprops = {};
		heapprops.Type = D3D12_HEAP_TYPE_DEFAULT;
		heapprops.CreationNodeMask = 1;
		heapprops.VisibleNodeMask = 1;

		// --- vertex buffer (slides 12 - 13) -----------------------------
		D3D12_RESOURCE_DESC vbDesc = {};
		vbDesc.Width = numVertices * vertexSizeInBytes;
		vbDesc.Height = 1;
		vbDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		vbDesc.DepthOrArraySize = 1;
		vbDesc.MipLevels = 1;
		vbDesc.SampleDesc.Count = 1;
		vbDesc.SampleDesc.Quality = 0;
		vbDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		vbDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

		check(core->device->CreateCommittedResource(&heapprops, D3D12_HEAP_FLAG_NONE, &vbDesc,
			D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&vertexBuffer)),
			"CreateCommittedResource (mesh vertex buffer)");

		// Upload the vertex data to the GPU
		core->uploadResource(vertexBuffer, vertices, numVertices * vertexSizeInBytes,
			D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);

		vbView.BufferLocation = vertexBuffer->GetGPUVirtualAddress();
		vbView.SizeInBytes = numVertices * vertexSizeInBytes;
		vbView.StrideInBytes = vertexSizeInBytes;

		// --- index buffer (slides 14 - 15) ------------------------------
		D3D12_RESOURCE_DESC ibDesc = {};
		ibDesc.Width = numIndices * sizeof(unsigned int);
		ibDesc.Height = 1;
		ibDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		ibDesc.DepthOrArraySize = 1;
		ibDesc.MipLevels = 1;
		ibDesc.SampleDesc.Count = 1;
		ibDesc.SampleDesc.Quality = 0;
		ibDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		ibDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

		check(core->device->CreateCommittedResource(&heapprops, D3D12_HEAP_FLAG_NONE, &ibDesc,
			D3D12_RESOURCE_STATE_COMMON, NULL, IID_PPV_ARGS(&indexBuffer)),
			"CreateCommittedResource (mesh index buffer)");

		core->uploadResource(indexBuffer, indices, numIndices * sizeof(unsigned int),
			D3D12_RESOURCE_STATE_INDEX_BUFFER);

		ibView.BufferLocation = indexBuffer->GetGPUVirtualAddress();
		ibView.Format = DXGI_FORMAT_R32_UINT;
		ibView.SizeInBytes = numIndices * sizeof(unsigned int);
		numMeshIndices = numIndices;
	}

	void init(Core* core, std::vector<STATIC_VERTEX> vertices, std::vector<unsigned int> indices)
	{
		init(core, &vertices[0], sizeof(STATIC_VERTEX), (int)vertices.size(),
			&indices[0], (int)indices.size());

		inputLayoutDesc = VertexLayoutCache::getStaticLayout();
	}

	void init(Core* core, std::vector<ANIMATED_VERTEX> vertices, std::vector<unsigned int> indices)
	{
		init(core, &vertices[0], sizeof(ANIMATED_VERTEX), (int)vertices.size(),
			&indices[0], (int)indices.size());
		
		inputLayoutDesc = VertexLayoutCache::getAnimatedLayout();
	}

	// -------------------------------------------------------------------
	// Shape helpers (slides 21 - 36)
	// -------------------------------------------------------------------

	// slide 21: one vertex of a shape
	static STATIC_VERTEX addVertex(Vec3 p, Vec3 n, float tu, float tv)
	{
		STATIC_VERTEX v;
		v.pos = p;
		v.normal = n;

		// The generated shapes have no real UV tangents, but normal mapping
		// needs a tangent basis: any vector perpendicular to the normal will do
		Vec3 tangent = (fabsf(n.y) < 0.99f) ? Vec3(0, 1, 0).Cross(n) : Vec3(1, 0, 0).Cross(n);
		tangent = tangent.normalize();
		v.tangent = Vec4(tangent.x, tangent.y, tangent.z, 1.0f);

		v.tu = tu;
		v.tv = tv;
		return v;
	}

	// slides 27 - 30: a cube from -1 to 1, 4 vertices per face so that every
	// face can have its own normal
	static void createCube(std::vector<STATIC_VERTEX>& vertices, std::vector<unsigned int>& indices)
	{
		const Vec3 p0(-1.0f, -1.0f, -1.0f);
		const Vec3 p1(1.0f, -1.0f, -1.0f);
		const Vec3 p2(1.0f, 1.0f, -1.0f);
		const Vec3 p3(-1.0f, 1.0f, -1.0f);
		const Vec3 p4(-1.0f, -1.0f, 1.0f);
		const Vec3 p5(1.0f, -1.0f, 1.0f);
		const Vec3 p6(1.0f, 1.0f, 1.0f);
		const Vec3 p7(-1.0f, 1.0f, 1.0f);

		// front
		vertices.push_back(addVertex(p0, Vec3(0, 0, -1), 0, 1));
		vertices.push_back(addVertex(p1, Vec3(0, 0, -1), 1, 1));
		vertices.push_back(addVertex(p2, Vec3(0, 0, -1), 1, 0));
		vertices.push_back(addVertex(p3, Vec3(0, 0, -1), 0, 0));
		// back
		vertices.push_back(addVertex(p5, Vec3(0, 0, 1), 0, 1));
		vertices.push_back(addVertex(p4, Vec3(0, 0, 1), 1, 1));
		vertices.push_back(addVertex(p7, Vec3(0, 0, 1), 1, 0));
		vertices.push_back(addVertex(p6, Vec3(0, 0, 1), 0, 0));
		// left
		vertices.push_back(addVertex(p4, Vec3(-1, 0, 0), 0, 1));
		vertices.push_back(addVertex(p0, Vec3(-1, 0, 0), 1, 1));
		vertices.push_back(addVertex(p3, Vec3(-1, 0, 0), 1, 0));
		vertices.push_back(addVertex(p7, Vec3(-1, 0, 0), 0, 0));
		// right
		vertices.push_back(addVertex(p1, Vec3(1, 0, 0), 0, 1));
		vertices.push_back(addVertex(p5, Vec3(1, 0, 0), 1, 1));
		vertices.push_back(addVertex(p6, Vec3(1, 0, 0), 1, 0));
		vertices.push_back(addVertex(p2, Vec3(1, 0, 0), 0, 0));
		// top
		vertices.push_back(addVertex(p3, Vec3(0, 1, 0), 0, 1));
		vertices.push_back(addVertex(p2, Vec3(0, 1, 0), 1, 1));
		vertices.push_back(addVertex(p6, Vec3(0, 1, 0), 1, 0));
		vertices.push_back(addVertex(p7, Vec3(0, 1, 0), 0, 0));
		// bottom
		vertices.push_back(addVertex(p4, Vec3(0, -1, 0), 0, 1));
		vertices.push_back(addVertex(p5, Vec3(0, -1, 0), 1, 1));
		vertices.push_back(addVertex(p1, Vec3(0, -1, 0), 1, 0));
		vertices.push_back(addVertex(p0, Vec3(0, -1, 0), 0, 0));

		// two triangles per face (slide 30)
		for (unsigned int face = 0; face < 6; face++)
		{
			const unsigned int i = face * 4;
			indices.push_back(i + 0); indices.push_back(i + 1); indices.push_back(i + 2);
			indices.push_back(i + 0); indices.push_back(i + 2); indices.push_back(i + 3);
		}
	}

	// slides 34 - 36: a UV sphere
	static void createSphere(std::vector<STATIC_VERTEX>& vertices, std::vector<unsigned int>& indices,
		int rings, int segments, float radius)
	{
		// vertices
		for (int lat = 0; lat <= rings; lat++)
		{
			const float theta = lat * PI / rings;
			const float sinTheta = sinf(theta);
			const float cosTheta = cosf(theta);

			for (int lon = 0; lon <= segments; lon++)
			{
				const float phi = lon * TWO_PI / segments;
				const float sinPhi = sinf(phi);
				const float cosPhi = cosf(phi);

				const Vec3 position(radius * sinTheta * cosPhi, radius * cosTheta, radius * sinTheta * sinPhi);
				const Vec3 normal = position.normalize();
				const float tu = 1.0f - (float)lon / segments;
				const float tv = 1.0f - (float)lat / rings;

				vertices.push_back(addVertex(position, normal, tu, tv));
			}
		}

		// indices: two triangles per quad of the grid
		for (int lat = 0; lat < rings; lat++)
		{
			for (int lon = 0; lon < segments; lon++)
			{
				const unsigned int current = lat * (segments + 1) + lon;
				const unsigned int next = current + segments + 1;

				indices.push_back(current);
				indices.push_back(next);
				indices.push_back(current + 1);
				indices.push_back(current + 1);
				indices.push_back(next);
				indices.push_back(next + 1);
			}
		}
	}

	void draw(Core* core)
	{
		ID3D12GraphicsCommandList4* commandList = core->getCommandList();
		commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		commandList->IASetVertexBuffers(0, 1, &vbView);
		commandList->IASetIndexBuffer(&ibView);
		commandList->DrawIndexedInstanced(numMeshIndices, 1, 0, 0, 0);
	}

	// Draw the same geometry once per instance in one call (Game Graphics
	// slides 18 - 24). The vertex shader reads each instance's world matrix
	// from a structured buffer using SV_InstanceID.
	void drawInstanced(Core* core, unsigned int instanceCount)
	{
		ID3D12GraphicsCommandList4* commandList = core->getCommandList();
		commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		commandList->IASetVertexBuffers(0, 1, &vbView);
		commandList->IASetIndexBuffer(&ibView);
		commandList->DrawIndexedInstanced(numMeshIndices, instanceCount, 0, 0, 0);
	}
};
