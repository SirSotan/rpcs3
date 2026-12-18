#pragma once

#include <d3d11.h>
#include <dxgi1_3.h>
#include <wrl/client.h>
#include <atomic>
#include <cstring>
#include <cstdint>

#ifdef _MSC_VER
#pragma comment(lib, "dxgi.lib")
#endif

namespace vk
{
	// Three single-producer/single-consumer slots. Publication is a CPU
	// notification only. Key 1 is the proof that Vulkan finished both eyes.
	class pageflip_gpu
	{
		template<class T> using ptr = Microsoft::WRL::ComPtr<T>;
		struct slot
		{
			ptr<ID3D11Texture2D> texture;
			ptr<IDXGIKeyedMutex> keyed;
			VkImage image{};
			VkDeviceMemory memory{};
			std::atomic<std::uint64_t> serial{0};
			bool stereo = false;
			bool invert = false;
			bool markers = false;
		};

		VkDevice dev{};
		slot m_slots[3];
		slot* writing = nullptr;
		std::uint64_t produced = 0;
		std::uint64_t consumed = 0;
		UINT width = 0;
		UINT height = 0;
		ptr<ID3D11Device> device;

		bool import_texture(slot& target, VkPhysicalDevice gpu)
		{
			D3D11_TEXTURE2D_DESC desc{};
			desc.Width = width;
			desc.Height = height * 2;
			desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
			desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
			desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
			desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
			ptr<IDXGIResource1> resource;
			if (FAILED(device->CreateTexture2D(&desc, nullptr, &target.texture)) ||
				FAILED(target.texture.As(&target.keyed)) || FAILED(target.texture.As(&resource)))
				return false;

			constexpr auto type = VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT;
			VkExternalMemoryImageCreateInfo external{};
			external.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
			external.handleTypes = type;
			VkImageCreateInfo image{};
			image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
			image.pNext = &external;
			image.imageType = VK_IMAGE_TYPE_2D;
			image.format = VK_FORMAT_B8G8R8A8_UNORM;
			image.extent = {width, height * 2, 1};
			image.mipLevels = image.arrayLayers = 1;
			image.samples = VK_SAMPLE_COUNT_1_BIT;
			image.tiling = VK_IMAGE_TILING_OPTIMAL;
			image.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;

			VkPhysicalDeviceExternalImageFormatInfo handle_info{};
			handle_info.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO;
			handle_info.handleType = type;
			VkPhysicalDeviceImageFormatInfo2 format{};
			format.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2;
			format.pNext = &handle_info;
			format.type = image.imageType;
			format.format = image.format;
			format.tiling = image.tiling;
			format.usage = image.usage;
			VkExternalImageFormatProperties ext_props{};
			ext_props.sType = VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES;
			VkImageFormatProperties2 props{};
			props.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2;
			props.pNext = &ext_props;
			if (vkGetPhysicalDeviceImageFormatProperties2(gpu, &format, &props) != VK_SUCCESS ||
				!(ext_props.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT) ||
				vkCreateImage(dev, &image, nullptr, &target.image) != VK_SUCCESS)
				return false;

			auto get_props = reinterpret_cast<PFN_vkGetMemoryWin32HandlePropertiesKHR>(
				vkGetDeviceProcAddr(dev, "vkGetMemoryWin32HandlePropertiesKHR"));
			HANDLE handle = nullptr;
			if (!get_props || FAILED(resource->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr, &handle)))
				return false;

			VkMemoryWin32HandlePropertiesKHR bits{};
			bits.sType = VK_STRUCTURE_TYPE_MEMORY_WIN32_HANDLE_PROPERTIES_KHR;
			VkMemoryRequirements requirements{};
			vkGetImageMemoryRequirements(dev, target.image, &requirements);
			VkPhysicalDeviceMemoryProperties memories{};
			vkGetPhysicalDeviceMemoryProperties(gpu, &memories);
			bool ok = false;
			if (get_props(dev, type, handle, &bits) == VK_SUCCESS)
			{
				VkMemoryDedicatedAllocateInfo dedicated{};
				dedicated.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
				dedicated.image = target.image;
				VkImportMemoryWin32HandleInfoKHR source{};
				source.sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR;
				source.pNext = &dedicated;
				source.handleType = type;
				source.handle = handle;
				VkMemoryAllocateInfo alloc{};
				alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
				alloc.pNext = &source;
				alloc.allocationSize = requirements.size;
				for (UINT i = 0; i < memories.memoryTypeCount; ++i)
				{
					if (!(bits.memoryTypeBits & requirements.memoryTypeBits & (1u << i)) ||
						!(memories.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
						continue;
					alloc.memoryTypeIndex = i;
					if (vkAllocateMemory(dev, &alloc, nullptr, &target.memory) == VK_SUCCESS)
					{
						ok = vkBindImageMemory(dev, target.image, target.memory, 0) == VK_SUCCESS;
						break;
					}
				}
			}
			CloseHandle(handle);
			return ok;
		}

	public:
		~pageflip_gpu()
		{
			for (auto& entry : m_slots)
			{
				if (entry.image) vkDestroyImage(dev, entry.image, nullptr);
				if (entry.memory) vkFreeMemory(dev, entry.memory, nullptr);
			}
		}

		bool init(VkPhysicalDevice gpu, VkDevice logical, UINT w, UINT h)
		{
			dev = logical;
			width = w;
			height = h;
			VkPhysicalDeviceIDProperties id{};
			id.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES;
			VkPhysicalDeviceProperties2 props{};
			props.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
			props.pNext = &id;
			vkGetPhysicalDeviceProperties2(gpu, &props);
			ptr<IDXGIFactory1> factory;
			if (!id.deviceLUIDValid || FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))
				return false;
			for (UINT index = 0; ; ++index)
			{
				ptr<IDXGIAdapter1> adapter;
				DXGI_ADAPTER_DESC1 desc{};
				if (FAILED(factory->EnumAdapters1(index, &adapter)))
					return false;
				if (FAILED(adapter->GetDesc1(&desc)) || std::memcmp(&desc.AdapterLuid, id.deviceLUID, VK_LUID_SIZE))
					continue;
				if (FAILED(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
					nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, nullptr)))
					return false;
				break;
			}
			for (auto& entry : m_slots)
				if (!import_texture(entry, gpu))
					return false;
			return true;
		}

		ID3D11Device* d3d() const { return device.Get(); }

		// Record only on the renderer thread. The entire pair is discarded if
		// the consumer is behind, never an individual view.
		void copy(VkCommandBuffer cmd, UINT family, VkImage src, bool first, bool last,
			VkDeviceMemory& acquire, VkDeviceMemory& release)
		{
			if (first)
			{
				writing = nullptr;
				for (auto& entry : m_slots)
				{
					if (!entry.serial.load(std::memory_order_acquire))
					{
						writing = &entry;
						break;
					}
				}
			}
			if (!writing)
				return;

			VkImageMemoryBarrier barrier{};
			barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
			barrier.image = writing->image;
			barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
			if (first)
			{
				acquire = writing->memory;
				barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL;
				barrier.dstQueueFamilyIndex = family;
				barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
				barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
				barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
				vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
					0, 0, nullptr, 0, nullptr, 1, &barrier);
			}
			VkImageCopy region{};
			region.srcSubresource = region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
			region.dstOffset.y = first ? 0 : static_cast<int>(height);
			region.extent = {width, height, 1};
			vkCmdCopyImage(cmd, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, writing->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
			if (last)
			{
				release = writing->memory;
				barrier.srcQueueFamilyIndex = family;
				barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL;
				barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
				barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
				barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
				barrier.dstAccessMask = 0;
				vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
					0, 0, nullptr, 0, nullptr, 1, &barrier);
			}
		}

		void publish(bool stereo, bool invert, bool markers)
		{
			if (!writing)
				return;
			writing->stereo = stereo;
			writing->invert = invert;
			writing->markers = markers;
			writing->serial.store(++produced, std::memory_order_release);
			writing = nullptr;
		}

		// Only the DXGI thread touches the immediate context. Never wait for
		// an unfinished pair at a refresh deadline or roll back to an older one.
		HRESULT consume(ID3D11DeviceContext* context, ID3D11Texture2D* left, ID3D11Texture2D* right,
			bool& stereo, bool& invert, bool& markers)
		{
			const auto before = consumed;
			for (auto& entry : m_slots)
			{
				const auto serial = entry.serial.load(std::memory_order_acquire);
				if (!serial)
					continue;
				const HRESULT status = entry.keyed->AcquireSync(1, 0);
				if (status == WAIT_TIMEOUT)
					continue;
				if (status != S_OK)
					return E_FAIL;
				if (serial > consumed)
				{
					consumed = serial;
					stereo = entry.stereo;
					invert = entry.invert;
					markers = entry.markers;
					D3D11_BOX box{0, 0, 0, width, height, 1};
					context->CopySubresourceRegion(left, 0, 0, 0, 0, entry.texture.Get(), 0, &box);
					if (stereo)
					{
						box.top = height;
						box.bottom = height * 2;
						context->CopySubresourceRegion(right, 0, 0, 0, 0, entry.texture.Get(), 0, &box);
					}
				}
				if (FAILED(entry.keyed->ReleaseSync(0)))
					return E_FAIL;
				entry.serial.store(0, std::memory_order_release);
			}
			return consumed != before ? S_OK : S_FALSE;
		}
	};
}
