#include <dxgi1_6.h>
#include <wrl/client.h>

#include <iomanip>
#include <iostream>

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
		std::wcout << L'\n';
	}

	if (index == 0)
	{
		std::wcout << L"No DXGI adapters found.\n";
	}

	return 0;
}
