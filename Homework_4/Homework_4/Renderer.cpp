#include "Renderer.h"

#include <QtCore/QStringList>
#include <QtWidgets/QInputDialog>

#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

namespace
{
constexpr UINT renderTargetWidth = 800;
constexpr UINT renderTargetHeight = 600;
constexpr DXGI_FORMAT renderTargetFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr FLOAT clearColors[][4] = {
	{ 1.0f, 0.0f, 0.0f, 1.0f },
	{ 0.0f, 1.0f, 0.0f, 1.0f },
	{ 0.0f, 0.0f, 1.0f, 1.0f }
};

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

}

bool Renderer::Initialize()
{
	if (initialized)
	{
		return true;
	}
	commandListSubmitted = false;
	fenceValue = 0;
	fence.Reset();
	renderTargetView = {};
	readbackFootprint = {};
	readbackSize = 0;
	renderTargetHeap.Reset();
	readbackBuffer.Reset();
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

	QStringList choices;
	std::vector<std::size_t> indices;
	for (std::size_t i = 0; i < adapters.size(); ++i)
	{
		if (adapters[i].supportsD3D12)
		{
			DXGI_ADAPTER_DESC3 description = {};
			if (!Check(adapters[i].adapter->GetDesc3(&description), L"get adapter description"))
			{
				return false;
			}
			choices.append(QString::number(static_cast<qulonglong>(i)) + QStringLiteral(": ")
				+ QString::fromWCharArray(description.Description));
			indices.push_back(i);
		}
	}
	if (choices.isEmpty())
	{
		std::wcerr << L"No enumerated adapter could create a Direct3D 12 device.\n";
		return false;
	}
	bool accepted = false;
	const QString choice = QInputDialog::getItem(nullptr, QStringLiteral("Choose GPU"),
		QStringLiteral("Direct3D 12 adapter:"), choices, 0, false, &accepted);
	if (!accepted)
	{
		std::wcerr << L"Adapter selection cancelled.\n";
		return false;
	}
	const int choiceIndex = choices.indexOf(choice);
	if (choiceIndex < 0)
	{
		std::wcerr << L"Invalid adapter selection.\n";
		return false;
	}
	const std::size_t selectedIndex = indices[static_cast<std::size_t>(choiceIndex)];
	adapter = adapters[selectedIndex].adapter;

	if (!CreateDevice(selectedIndex) || !CreateCommandManagers() || !CreateRenderTarget() || !CreateReadbackBuffer() ||
		!Check(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(fence.GetAddressOf())),
			L"create GPU completion fence"))
	{
		return false;
	}

	initialized = true;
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
		optimizedClear.Color[i] = clearColors[0][i];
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

bool Renderer::CreateReadbackBuffer()
{
	const D3D12_RESOURCE_DESC texture = renderTarget->GetDesc();
	device->GetCopyableFootprints(&texture, 0, 1, 0, &readbackFootprint, nullptr, nullptr, &readbackSize);
	if (readbackSize == 0 || readbackSize == UINT64_MAX || readbackSize > SIZE_MAX)
	{
		std::wcerr << L"Invalid readback buffer size.\n";
		return false;
	}

	D3D12_HEAP_PROPERTIES heap = {};
	heap.Type = D3D12_HEAP_TYPE_READBACK;
	heap.CreationNodeMask = 1;
	heap.VisibleNodeMask = 1;

	D3D12_RESOURCE_DESC buffer = {};
	buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	buffer.Width = readbackSize;
	buffer.Height = 1;
	buffer.DepthOrArraySize = 1;
	buffer.MipLevels = 1;
	buffer.SampleDesc.Count = 1;
	buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	return Check(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer,
		D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(readbackBuffer.GetAddressOf())),
		L"create readback buffer");
}

bool Renderer::RenderFrame(std::uint64_t frameIndex, QImage& image)
{
	if (!initialized)
	{
		std::wcerr << L"Renderer is not initialized.\n";
		return false;
	}
	if (commandListSubmitted && (!Check(commandAllocator->Reset(), L"reset command allocator") ||
		!Check(commandList->Reset(commandAllocator.Get(), nullptr), L"reset command list")))
	{
		return false;
	}

	commandList->OMSetRenderTargets(1, &renderTargetView, FALSE, nullptr);
	commandList->ClearRenderTargetView(renderTargetView, clearColors[(frameIndex / 60) % _countof(clearColors)], 0, nullptr);

	D3D12_RESOURCE_BARRIER barrier = {};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = renderTarget.Get();
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
	commandList->ResourceBarrier(1, &barrier);

	D3D12_TEXTURE_COPY_LOCATION source = {};
	source.pResource = renderTarget.Get();
	source.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
	source.SubresourceIndex = 0;
	D3D12_TEXTURE_COPY_LOCATION destination = {};
	destination.pResource = readbackBuffer.Get();
	destination.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
	destination.PlacedFootprint = readbackFootprint;
	commandList->CopyTextureRegion(&destination, 0, 0, 0, &source, nullptr);

	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
	commandList->ResourceBarrier(1, &barrier);
	if (!Check(commandList->Close(), L"close command list"))
	{
		return false;
	}

	ID3D12CommandList* lists[] = { commandList.Get() };
	commandQueue->ExecuteCommandLists(1, lists);
	commandListSubmitted = true;
	++fenceValue;
	if (!Check(commandQueue->Signal(fence.Get(), fenceValue), L"signal GPU completion fence") ||
		!Check(fence->SetEventOnCompletion(fenceValue, nullptr), L"wait for GPU completion") ||
		!Check(device->GetDeviceRemovedReason(), L"complete GPU commands"))
	{
		return false;
	}

	void* mapped = nullptr;
	const D3D12_RANGE readRange = { 0, static_cast<SIZE_T>(readbackSize) };
	if (!Check(readbackBuffer->Map(0, &readRange, &mapped), L"map readback buffer"))
	{
		return false;
	}
	const BYTE* pixels = static_cast<const BYTE*>(mapped) + static_cast<SIZE_T>(readbackFootprint.Offset);
	const QImage view(pixels, renderTargetWidth, renderTargetHeight,
		readbackFootprint.Footprint.RowPitch, QImage::Format_RGBA8888);
	image = view.copy();
	const D3D12_RANGE writtenRange = { 0, 0 };
	readbackBuffer->Unmap(0, &writtenRange);
	if (image.isNull())
	{
		std::wcerr << L"Failed to copy the readback image.\n";
		return false;
	}
	return true;
}
