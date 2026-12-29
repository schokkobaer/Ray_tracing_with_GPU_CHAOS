#pragma once

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <cstddef>

class Renderer
{
public:
	bool Render();

private:
	bool PrepareForRendering();
	bool CreateDevice(std::size_t selectedIndex);
	bool CreateCommandManagers();
	bool CreateRenderTarget();
	bool CreateReadbackBuffer();
	bool RenderImages();

	bool rendered = false;
	Microsoft::WRL::ComPtr<IDXGIFactory6> factory;
	Microsoft::WRL::ComPtr<IDXGIAdapter4> adapter;
	Microsoft::WRL::ComPtr<ID3D12Device> device;
	Microsoft::WRL::ComPtr<ID3D12CommandQueue> commandQueue;
	Microsoft::WRL::ComPtr<ID3D12CommandAllocator> commandAllocator;
	Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList;
	Microsoft::WRL::ComPtr<ID3D12Resource> renderTarget;
	Microsoft::WRL::ComPtr<ID3D12Resource> readbackBuffer;
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> renderTargetHeap;
	D3D12_CPU_DESCRIPTOR_HANDLE renderTargetView = {};
	D3D12_PLACED_SUBRESOURCE_FOOTPRINT readbackFootprint = {};
	UINT64 readbackSize = 0;
};
