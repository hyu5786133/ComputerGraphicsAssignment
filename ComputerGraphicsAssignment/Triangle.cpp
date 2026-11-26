#include "Triangle.h"

#include "Core.h"

ScreenSpaceTriangle::ScreenSpaceTriangle()
{
	// slide 16: a triangle in screen space (clip space, z = 0).
	// Position.y = +1 is the top of the screen.
	vertices[0].position = Vec3(0.0f, 1.0f, 0.0f);
	vertices[0].colour = Colour(0.0f, 1.0f, 0.0f);		// green, top
	vertices[1].position = Vec3(-1.0f, -1.0f, 0.0f);
	vertices[1].colour = Colour(1.0f, 0.0f, 0.0f);		// red, bottom left
	vertices[2].position = Vec3(1.0f, -1.0f, 0.0f);
	vertices[2].colour = Colour(0.0f, 0.0f, 1.0f);		// blue, bottom right

	// slide 22: one element per member of PRIM_VERTEX. The semantic names have
	// to match the VS_INPUT struct in VertexShader.txt, and the formats have to
	// match the C++ types (Vec3 = 3 floats, Colour's r/g/b = 3 floats).
	inputLayout[0] = { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,
		D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
	inputLayout[1] = { "COLOUR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0,
		D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };

	inputLayoutDesc.NumElements = 2;
	inputLayoutDesc.pInputElementDescs = inputLayout;
}

ScreenSpaceTriangle::~ScreenSpaceTriangle()
{
	if (vertexBuffer != nullptr)
		vertexBuffer->Release();
}

void ScreenSpaceTriangle::init(Core* core, void* vertices, int vertexSizeInBytes, int numVertices)
{
	// The vertex buffer itself lives in GPU memory (slide 17)
	D3D12_HEAP_PROPERTIES heapprops = {};
	heapprops.Type = D3D12_HEAP_TYPE_DEFAULT;
	heapprops.CreationNodeMask = 1;
	heapprops.VisibleNodeMask = 1;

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

	// The slide creates this in D3D12_RESOURCE_STATE_COMMON and that is what
	// D3D12 actually does: buffers can only ever be created in COMMON, the
	// initial state is ignored (the debug layer says so). The copy in
	// uploadResource() promotes it to COPY_DEST implicitly, and the barrier
	// after the copy moves it on to VERTEX_AND_CONSTANT_BUFFER.
	check(core->device->CreateCommittedResource(&heapprops, D3D12_HEAP_FLAG_NONE, &vbDesc,
		D3D12_RESOURCE_STATE_COMMON, NULL, IID_PPV_ARGS(&vertexBuffer)), "CreateCommittedResource (vertex buffer)");

	// Copy the vertices up to the GPU (slide 19)
	core->uploadResource(vertexBuffer, vertices, numVertices * vertexSizeInBytes,
		D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);

	// The view tells the input assembler where the buffer is and how big the
	// vertices are (slide 20)
	vbView.BufferLocation = vertexBuffer->GetGPUVirtualAddress();
	vbView.StrideInBytes = vertexSizeInBytes;
	vbView.SizeInBytes = numVertices * vertexSizeInBytes;

	this->numVertices = numVertices;
}

void ScreenSpaceTriangle::draw(Core* core)
{
	ID3D12GraphicsCommandList4* commandList = core->getCommandList();

	// slide 23: what kind of geometry, where it is, and draw it
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	commandList->IASetVertexBuffers(0, 1, &vbView);
	commandList->DrawInstanced(numVertices, 1, 0, 0);
}
