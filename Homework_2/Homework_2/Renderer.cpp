#include "Renderer.h"

#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

namespace
{
constexpr UINT renderTargetWidth = 800;
constexpr UINT renderTargetHeight = 600;
constexpr DXGI_FORMAT renderTargetFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr FLOAT clearColor[] = { 0.1f, 0.2f, 0.4f, 1.0f };

struct AdapterEntry
{
	Microsoft::WRL::ComPtr<IDXGIAdapter4> adapter;
	bool supportsD3D12;
};

bool Check(HRESULT hr, const std::wstring& what)
{
	if (SUCCEEDED(hr))
	{
		return true;
	}
	std::wcerr << L"Failed to " << what << L" (HRESULT 0x"
		<< std::hex << static_cast<unsigned long>(hr) << std::dec << L").\n";
	return false;
}

const wchar_t* VendorName(UINT vendorId)
{
	switch (vendorId)
	{
	case 0x1002: return L"AMD";
	case 0x10DE: return L"NVIDIA";
	case 0x8086: return L"Intel";
	case 0x1414: return L"Microsoft";
	case 0x13B5: return L"Arm";
	case 0x5143: return L"Qualcomm";
	default: return L"Unknown";
	}
}

void PrintMemory(const wchar_t* label, SIZE_T bytes)
{
	constexpr double bytesPerMiB = 1024.0 * 1024.0;
	std::wcout << L"  " << label << L": " << bytes << L" bytes ("
		<< std::fixed << std::setprecision(2)
		<< static_cast<double>(bytes) / bytesPerMiB << L" MiB)\n";
}

void PrintAdapter(UINT index, const DXGI_ADAPTER_DESC3& description, HRESULT probeResult)
{
	std::wcout << L"Adapter " << index << L":\n"
		<< L"  Model: " << description.Description << L'\n'
		<< L"  Vendor: " << VendorName(description.VendorId)
		<< L" (ID: 0x" << std::hex << description.VendorId << std::dec << L")\n"
		<< L"  Device ID: 0x" << std::hex << description.DeviceId << std::dec << L'\n'
		<< L"  Type: " << ((description.Flags & DXGI_ADAPTER_FLAG3_SOFTWARE)
			? L"Software" : L"Hardware") << L'\n';
	PrintMemory(L"Dedicated video memory", description.DedicatedVideoMemory);
	PrintMemory(L"Dedicated system memory", description.DedicatedSystemMemory);
	PrintMemory(L"Shared system memory", description.SharedSystemMemory);
	if (SUCCEEDED(probeResult))
	{
		std::wcout << L"  Direct3D 12: Available\n\n";
	}
	else
	{
		std::wcout << L"  Direct3D 12: Unavailable (HRESULT 0x"
			<< std::hex << static_cast<unsigned long>(probeResult) << std::dec << L")\n\n";
	}
}

bool EnumerateAdapters(IDXGIFactory6* factory, std::vector<AdapterEntry>& adapters)
{
	for (UINT index = 0;; ++index)
	{
		Microsoft::WRL::ComPtr<IDXGIAdapter4> adapter;
		HRESULT result = factory->EnumAdapterByGpuPreference(index, DXGI_GPU_PREFERENCE_UNSPECIFIED,
			IID_PPV_ARGS(adapter.GetAddressOf()));
		if (result == DXGI_ERROR_NOT_FOUND)
		{
			return true;
		}
		if (!Check(result, L"enumerate adapter " + std::to_wstring(index)))
		{
			return false;
		}

		DXGI_ADAPTER_DESC3 description = {};
		if (!Check(adapter->GetDesc3(&description), L"get description for adapter " + std::to_wstring(index)))
		{
			return false;
		}

		IDXGIAdapter1* adapter1 = adapter.Get();
		result = D3D12CreateDevice(adapter1, D3D_FEATURE_LEVEL_11_0,
			__uuidof(ID3D12Device), nullptr);
		PrintAdapter(index, description, result);
		adapters.push_back({ adapter, SUCCEEDED(result) });
	}
}

bool ChooseAdapter(const std::vector<AdapterEntry>& adapters, size_t& selectedIndex)
{
	bool hasCompatibleAdapter = false;
	for (const auto& entry : adapters)
	{
		if (entry.supportsD3D12)
		{
			hasCompatibleAdapter = true;
			break;
		}
	}
	if (!hasCompatibleAdapter)
	{
		std::wcerr << L"No enumerated adapter could create a Direct3D 12 device.\n";
		return false;
	}

	for (;;)
	{
		std::wcout << L"Enter the number of an available adapter: " << std::flush;
		std::wstring input;
		if (!std::getline(std::wcin, input))
		{
			std::wcerr << L"Failed to read adapter selection.\n";
			return false;
		}

		std::wistringstream selection(input);
		if (!input.empty() && input.find_first_not_of(L"0123456789") == std::wstring::npos
			&& (selection >> selectedIndex) && selectedIndex < adapters.size()
			&& adapters[selectedIndex].supportsD3D12)
		{
			return true;
		}
		std::wcerr << L"Invalid or unavailable adapter. Please try again.\n";
	}
}
}

bool Renderer::Render()
{
	if (rendered)
	{
		return true;
	}
	if (!PrepareForRendering() || !ClearRenderTarget())
	{
		return false;
	}
	rendered = true;
	std::wcout << L"Offscreen render target cleared.\n";
	return true;
}

bool Renderer::PrepareForRendering()
{
	renderTargetView = {};
	renderTargetHeap.Reset();
	renderTarget.Reset();
	commandList.Reset();
	commandAllocator.Reset();
	commandQueue.Reset();
	device.Reset();
	adapter.Reset();
	factory.Reset();

	if (!Check(CreateDXGIFactory2(0, IID_PPV_ARGS(factory.GetAddressOf())), L"create DXGI 1.6 factory"))
	{
		return false;
	}

	std::vector<AdapterEntry> adapters;
	if (!EnumerateAdapters(factory.Get(), adapters))
	{
		return false;
	}

	std::size_t selectedIndex = 0;
	if (!ChooseAdapter(adapters, selectedIndex))
	{
		return false;
	}
	adapter = adapters[selectedIndex].adapter;

	if (!CreateDevice(selectedIndex) || !CreateCommandManagers() || !CreateRenderTarget())
	{
		return false;
	}

	std::wcout << L"Direct3D 12 device, command queue, allocator, and command list created.\n";
	return true;
}

bool Renderer::CreateDevice(std::size_t selectedIndex)
{
	IDXGIAdapter1* selectedAdapter = adapter.Get();
	if (!Check(D3D12CreateDevice(selectedAdapter, D3D_FEATURE_LEVEL_11_0,
		IID_PPV_ARGS(device.GetAddressOf())),
		L"create a Direct3D 12 device on adapter " + std::to_wstring(selectedIndex)))
	{
		return false;
	}
	std::wcout << L"Using adapter " << selectedIndex << L" for Direct3D 12.\n\n";
	return true;
}

bool Renderer::CreateCommandManagers()
{
	D3D12_COMMAND_QUEUE_DESC queueDescription = {};
	queueDescription.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
	queueDescription.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;

	if (!Check(device->CreateCommandQueue(&queueDescription, IID_PPV_ARGS(commandQueue.GetAddressOf())),
		L"create command queue"))
	{
		return false;
	}

	if (!Check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
		IID_PPV_ARGS(commandAllocator.GetAddressOf())), L"create command allocator"))
	{
		return false;
	}

	if (!Check(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, commandAllocator.Get(),
		nullptr, IID_PPV_ARGS(commandList.GetAddressOf())), L"create command list"))
	{
		return false;
	}

	return true;
}

bool Renderer::CreateRenderTarget()
{
	D3D12_HEAP_PROPERTIES heapProperties = {};
	heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;
	heapProperties.CreationNodeMask = 1;
	heapProperties.VisibleNodeMask = 1;

	D3D12_RESOURCE_DESC texture = {};
	texture.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	texture.Width = renderTargetWidth;
	texture.Height = renderTargetHeight;
	texture.DepthOrArraySize = 1;
	texture.MipLevels = 1;
	texture.Format = renderTargetFormat;
	texture.SampleDesc.Count = 1;
	texture.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
	texture.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

	D3D12_CLEAR_VALUE optimizedClear = {};
	optimizedClear.Format = renderTargetFormat;
	for (std::size_t i = 0; i < 4; ++i)
	{
		optimizedClear.Color[i] = clearColor[i];
	}
	if (!Check(device->CreateCommittedResource(&heapProperties, D3D12_HEAP_FLAG_NONE,
		&texture, D3D12_RESOURCE_STATE_RENDER_TARGET, &optimizedClear,
		IID_PPV_ARGS(renderTarget.GetAddressOf())), L"create render target texture"))
	{
		return false;
	}

	D3D12_DESCRIPTOR_HEAP_DESC heapDescription = {};
	heapDescription.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
	heapDescription.NumDescriptors = 1;
	heapDescription.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
	if (!Check(device->CreateDescriptorHeap(&heapDescription, IID_PPV_ARGS(renderTargetHeap.GetAddressOf())),
		L"create render target descriptor heap"))
	{
		return false;
	}

	renderTargetView = renderTargetHeap->GetCPUDescriptorHandleForHeapStart();
	device->CreateRenderTargetView(renderTarget.Get(), nullptr, renderTargetView);
	return true;
}

bool Renderer::ClearRenderTarget()
{
	Microsoft::WRL::ComPtr<ID3D12Fence> fence;
	if (!Check(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(fence.GetAddressOf())),
		L"create GPU completion fence"))
	{
		return false;
	}

	commandList->OMSetRenderTargets(1, &renderTargetView, FALSE, nullptr);
	commandList->ClearRenderTargetView(renderTargetView, clearColor, 0, nullptr);
	if (!Check(commandList->Close(), L"close command list"))
	{
		return false;
	}

	ID3D12CommandList* lists[] = { commandList.Get() };
	commandQueue->ExecuteCommandLists(1, lists);
	if (!Check(commandQueue->Signal(fence.Get(), 1), L"signal GPU completion fence") ||
		!Check(fence->SetEventOnCompletion(1, nullptr), L"wait for GPU completion"))
	{
		return false;
	}
	if (!Check(device->GetDeviceRemovedReason(), L"complete GPU commands"))
	{
		return false;
	}
	return true;
}
