#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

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

int main()
{
	Microsoft::WRL::ComPtr<IDXGIFactory6> factory;
	HRESULT result = CreateDXGIFactory2(0, IID_PPV_ARGS(factory.GetAddressOf()));
	if (FAILED(result))
	{
		std::wcerr << L"Failed to create DXGI 1.6 factory (HRESULT 0x"
			<< std::hex << static_cast<unsigned long>(result) << L").\n";
		return 1;
	}

	std::vector<Microsoft::WRL::ComPtr<IDXGIAdapter4>> compatibleAdapters;
	UINT index = 0;
	for (;; ++index)
	{
		Microsoft::WRL::ComPtr<IDXGIAdapter4> adapter;
		result = factory->EnumAdapterByGpuPreference(index, DXGI_GPU_PREFERENCE_UNSPECIFIED,
			IID_PPV_ARGS(adapter.GetAddressOf()));
		if (result == DXGI_ERROR_NOT_FOUND)
		{
			break;
		}
		if (FAILED(result))
		{
			std::wcerr << L"Failed to enumerate adapter " << index << L" (HRESULT 0x"
				<< std::hex << static_cast<unsigned long>(result) << L").\n";
			return 1;
		}

		DXGI_ADAPTER_DESC3 description = {};
		result = adapter->GetDesc3(&description);
		if (FAILED(result))
		{
			std::wcerr << L"Failed to get description for adapter " << index
				<< L" (HRESULT 0x" << std::hex << static_cast<unsigned long>(result)
				<< L").\n";
			return 1;
		}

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

		IDXGIAdapter1* adapter1 = adapter.Get();
		result = D3D12CreateDevice(adapter1, D3D_FEATURE_LEVEL_11_0,
			__uuidof(ID3D12Device), nullptr);
		if (SUCCEEDED(result))
		{
			compatibleAdapters.push_back(adapter);
			std::wcout << L"  Direct3D 12: Available\n\n";
		}
		else
		{
			compatibleAdapters.emplace_back();
			std::wcout << L"  Direct3D 12: Unavailable (HRESULT 0x"
				<< std::hex << static_cast<unsigned long>(result) << std::dec << L")\n\n";
		}
	}

	bool hasCompatibleAdapter = false;
	for (const auto& adapter : compatibleAdapters)
	{
		if (adapter)
		{
			hasCompatibleAdapter = true;
			break;
		}
	}
	if (!hasCompatibleAdapter)
	{
		std::wcerr << L"No enumerated adapter could create a Direct3D 12 device.\n";
		return 1;
	}

	size_t selectedIndex = 0;
	for (;;)
	{
		std::wcout << L"Enter the number of an available adapter: " << std::flush;
		std::wstring input;
		if (!std::getline(std::wcin, input))
		{
			std::wcerr << L"Failed to read adapter selection.\n";
			return 1;
		}

		std::wistringstream selection(input);
		if (!input.empty() && input.find_first_not_of(L"0123456789") == std::wstring::npos
			&& (selection >> selectedIndex) && selectedIndex < compatibleAdapters.size()
			&& compatibleAdapters[selectedIndex])
		{
			break;
		}
		std::wcerr << L"Invalid or unavailable adapter. Please try again.\n";
	}

	Microsoft::WRL::ComPtr<ID3D12Device> device;
	IDXGIAdapter1* selectedAdapter = compatibleAdapters[selectedIndex].Get();
	result = D3D12CreateDevice(selectedAdapter, D3D_FEATURE_LEVEL_11_0,
		IID_PPV_ARGS(device.GetAddressOf()));
	if (FAILED(result))
	{
		std::wcerr << L"Failed to create a Direct3D 12 device on adapter " << selectedIndex
			<< L" (HRESULT 0x" << std::hex << static_cast<unsigned long>(result) << L").\n";
		return 1;
	}
	std::wcout << L"Using adapter " << selectedIndex << L" for Direct3D 12.\n\n";

	D3D12_COMMAND_QUEUE_DESC queueDescription = {};
	queueDescription.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
	queueDescription.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;

	Microsoft::WRL::ComPtr<ID3D12CommandQueue> commandQueue;
	result = device->CreateCommandQueue(&queueDescription, IID_PPV_ARGS(commandQueue.GetAddressOf()));
	if (FAILED(result))
	{
		std::wcerr << L"Failed to create command queue (HRESULT 0x"
			<< std::hex << static_cast<unsigned long>(result) << L").\n";
		return 1;
	}

	Microsoft::WRL::ComPtr<ID3D12CommandAllocator> commandAllocator;
	result = device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
		IID_PPV_ARGS(commandAllocator.GetAddressOf()));
	if (FAILED(result))
	{
		std::wcerr << L"Failed to create command allocator (HRESULT 0x"
			<< std::hex << static_cast<unsigned long>(result) << L").\n";
		return 1;
	}

	Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList;
	result = device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, commandAllocator.Get(),
		nullptr, IID_PPV_ARGS(commandList.GetAddressOf()));
	if (FAILED(result))
	{
		std::wcerr << L"Failed to create command list (HRESULT 0x"
			<< std::hex << static_cast<unsigned long>(result) << L").\n";
		return 1;
	}

	std::wcout << L"Direct3D 12 device, command queue, allocator, and command list created.\n";
	return 0;
}
