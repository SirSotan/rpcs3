#define NOMINMAX
#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan.h>
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include <vector>
#include <cstring>

static HMODULE loader = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
#define VK_FUNC(name) static auto name = reinterpret_cast<PFN_##name>(GetProcAddress(loader, #name))
VK_FUNC(vkCreateInstance);
VK_FUNC(vkEnumeratePhysicalDevices);
VK_FUNC(vkGetPhysicalDeviceProperties2);
VK_FUNC(vkGetPhysicalDeviceQueueFamilyProperties);
VK_FUNC(vkCreateDevice);
VK_FUNC(vkGetDeviceProcAddr);
VK_FUNC(vkGetDeviceQueue);
VK_FUNC(vkGetPhysicalDeviceMemoryProperties);
VK_FUNC(vkGetPhysicalDeviceImageFormatProperties2);
VK_FUNC(vkCreateImage);
VK_FUNC(vkGetImageMemoryRequirements);
VK_FUNC(vkAllocateMemory);
VK_FUNC(vkBindImageMemory);
VK_FUNC(vkCreateCommandPool);
VK_FUNC(vkAllocateCommandBuffers);
VK_FUNC(vkBeginCommandBuffer);
VK_FUNC(vkEndCommandBuffer);
VK_FUNC(vkCmdPipelineBarrier);
VK_FUNC(vkCmdClearColorImage);
VK_FUNC(vkCmdCopyImage);
VK_FUNC(vkQueueSubmit);
VK_FUNC(vkQueueWaitIdle);
VK_FUNC(vkResetCommandPool);
VK_FUNC(vkDestroyCommandPool);
VK_FUNC(vkDestroyImage);
VK_FUNC(vkFreeMemory);
VK_FUNC(vkDestroyDevice);
VK_FUNC(vkDestroyInstance);

struct diagnostic_log
{
	std::atomic<unsigned> samples{0};
	template<class... T> void notice(const char* fmt,T... args)
	{
		std::printf(fmt,args...);
		std::puts("");
		if (std::strstr(fmt, "presents in"))
			++samples;
	}
	template<class... T> void warning(const char* fmt,T... args) { notice(fmt,args...); }
	template<class... T> void error(const char* fmt,T... args) { notice(fmt,args...); }
} rsx_log;

#include "../rpcs3/Emu/RSX/VK/vkutils/pageflip_presenter.hpp"
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
#define VK_OK(x) CHECK((x) == VK_SUCCESS)

int main(int argc, char**)
{
	CHECK(loader && vkGetPhysicalDeviceProperties2);
	VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
	app.apiVersion = VK_API_VERSION_1_1;
	VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
	ci.pApplicationInfo = &app;
	VkInstance instance{};
	VK_OK(vkCreateInstance(&ci, nullptr, &instance));
	UINT count = 0;
	VK_OK(vkEnumeratePhysicalDevices(instance, &count, nullptr));
	std::vector<VkPhysicalDevice> devices(count);
	VK_OK(vkEnumeratePhysicalDevices(instance, &count, devices.data()));
	VkPhysicalDevice gpu{};
	for (auto candidate : devices)
	{
		VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
		vkGetPhysicalDeviceProperties2(candidate, &props);
		if (props.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU || !gpu)
		{
			std::puts(props.properties.deviceName);
			gpu = candidate;
		}
	}
	CHECK(gpu);
	vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, nullptr);
	std::vector<VkQueueFamilyProperties> families(count);
	vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, families.data());
	UINT family = 0;
	while (family < count && !(families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT)) ++family;
	CHECK(family < count);
	float priority = 1.f;
	VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
	qci.queueFamilyIndex = family;
	qci.queueCount = 1;
	qci.pQueuePriorities = &priority;
	const char* extensions[] = {VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME, VK_KHR_WIN32_KEYED_MUTEX_EXTENSION_NAME};
	VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
	dc.queueCreateInfoCount = 1;
	dc.pQueueCreateInfos = &qci;
	dc.enabledExtensionCount = 2;
	dc.ppEnabledExtensionNames = extensions;
	VkDevice dev{};
	VK_OK(vkCreateDevice(gpu, &dc, nullptr, &dev));
	VkQueue queue{};
	vkGetDeviceQueue(dev, family, 0, &queue);
	VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
	pc.queueFamilyIndex = family;
	VkCommandPool pool{};
	VK_OK(vkCreateCommandPool(dev, &pc, nullptr, &pool));
	VkCommandBufferAllocateInfo ac{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
	ac.commandPool = pool;
	ac.commandBufferCount = 1;
	VkCommandBuffer cmd{};
	VK_OK(vkAllocateCommandBuffers(dev, &ac, &cmd));

	for (UINT width : {1280u,1920u})
	{
		const UINT height = width * 9 / 16;
		vk::pageflip_gpu bridge;
		CHECK(bridge.init(gpu, dev, width, height));
		VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
		image.imageType = VK_IMAGE_TYPE_2D;
		image.format = VK_FORMAT_B8G8R8A8_UNORM;
		image.extent = {width,height,1};
		image.mipLevels = image.arrayLayers = 1;
		image.samples = VK_SAMPLE_COUNT_1_BIT;
		image.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
		VkImage src{};
		VK_OK(vkCreateImage(dev, &image, nullptr, &src));
		VkMemoryRequirements req{};
		vkGetImageMemoryRequirements(dev, src, &req);
		VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
		alloc.allocationSize = req.size;
		while (!(req.memoryTypeBits & (1u << alloc.memoryTypeIndex))) ++alloc.memoryTypeIndex;
		VkDeviceMemory memory{};
		VK_OK(vkAllocateMemory(dev, &alloc, nullptr, &memory));
		VK_OK(vkBindImageMemory(dev, src, memory, 0));

		auto submit = [&](UINT n, bool stereo, bool visible, bool wait = true)
		{
			VK_OK(vkResetCommandPool(dev, pool, 0));
			VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
			VK_OK(vkBeginCommandBuffer(cmd, &begin));
			VkDeviceMemory acquire{}, release{};
			for (UINT eye = 0; eye < (stereo ? 2u : 1u); ++eye)
			{
				VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
				b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
				b.image = src;
				b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
				b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
				b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
				vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
				const float v = visible ? 0.18f : (n + eye * 100) / 255.f;
				VkClearColorValue color{{v,v,v,1.f}};
				vkCmdClearColorImage(cmd,src,b.newLayout,&color,1,&b.subresourceRange);
				b.oldLayout = b.newLayout;
				b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
				b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
				b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
				vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
				bridge.copy(cmd,family,src,eye == 0,!stereo || eye == 1,acquire,release);
			}
			VK_OK(vkEndCommandBuffer(cmd));
			CHECK(acquire == release);
			const uint64_t zero = 0, one = 1;
			const uint32_t timeout = 1000;
			VkWin32KeyedMutexAcquireReleaseInfoKHR keyed{VK_STRUCTURE_TYPE_WIN32_KEYED_MUTEX_ACQUIRE_RELEASE_INFO_KHR};
			keyed.acquireCount = keyed.releaseCount = 1;
			keyed.pAcquireSyncs = &acquire;
			keyed.pReleaseSyncs = &release;
			keyed.pAcquireKeys = &zero;
			keyed.pReleaseKeys = &one;
			keyed.pAcquireTimeouts = &timeout;
			VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};
			info.pNext = acquire ? &keyed : nullptr;
			info.commandBufferCount = 1;
			info.pCommandBuffers = &cmd;
			VK_OK(vkQueueSubmit(queue,1,&info,nullptr));
			bridge.publish(stereo,n & 1,false);
			if (wait) VK_OK(vkQueueWaitIdle(queue));
			return acquire != VK_NULL_HANDLE;
		};

		using Microsoft::WRL::ComPtr;
		ComPtr<ID3D11DeviceContext> context;
		bridge.d3d()->GetImmediateContext(&context);
		ComPtr<ID3D11Texture2D> eyes[2], staging;
		D3D11_TEXTURE2D_DESC desc{};
		desc.Width = width;
		desc.Height = height;
		desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
		desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
		for (auto& eye : eyes)
			CHECK(SUCCEEDED(bridge.d3d()->CreateTexture2D(&desc,nullptr,&eye)));
		desc.Usage = D3D11_USAGE_STAGING;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		CHECK(SUCCEEDED(bridge.d3d()->CreateTexture2D(&desc,nullptr,&staging)));
		for (UINT n = 1; n <= 60; ++n)
		{
			if (n % 5 == 0)
			{
				CHECK(submit(n-2,true,false));
				CHECK(submit(n-1,true,false));
			}
			CHECK(submit(n,n % 7 != 0,false));
			if (n % 5 == 0) CHECK(!submit(n+1,true,false));
			bool stereo{}, invert{}, markers{};
			auto status = bridge.consume(context.Get(),eyes[0].Get(),eyes[1].Get(),stereo,invert,markers);
			CHECK(status == S_OK && stereo == (n % 7 != 0) && invert == bool(n & 1));
			for (UINT i = 0; i < (stereo ? 2u : 1u); ++i)
			{
				context->CopyResource(staging.Get(),eyes[i].Get());
				D3D11_MAPPED_SUBRESOURCE map{};
				CHECK(SUCCEEDED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&map)));
				for (UINT y : {0u,height/2,height-1})
					for (UINT x : {0u,width/2,width-1})
						CHECK(static_cast<unsigned char*>(map.pData)[y*map.RowPitch+x*4] == n+i*100);
				context->Unmap(staging.Get(),0);
			}
		}
		std::printf("%ux%u: 60 pixel checks, saturation, mono and inversion passed\n",width,height);
		// Poll the actual shared key without waiting for Vulkan completion first.
		// Idle only after consuming, for legal command pool reuse in this test.
		bool stereo{}, invert{}, markers{};
		const auto start_async = GetTickCount64();
		for (UINT n = 0; n < 300; ++n)
		{
			CHECK(submit(n % 100,true,false,false));
			const auto deadline = GetTickCount64() + 2000;
			HRESULT result;
			do
			{
				result = bridge.consume(context.Get(),eyes[0].Get(),eyes[1].Get(),stereo,invert,markers);
				if (result == S_FALSE) SwitchToThread();
			} while (result == S_FALSE && GetTickCount64() < deadline);
			CHECK(result == S_OK && stereo && invert == bool(n & 1));
			context->Flush();
			VK_OK(vkQueueWaitIdle(queue));
		}
		std::printf("%ux%u: 300 async handoffs in %llu ms\n",width,height,GetTickCount64()-start_async);
		if (argc > 1 && width == 1920)
		{
			HWND window = CreateWindowExW(0,L"STATIC",L"RPCS3 v2 GPU test",WS_OVERLAPPEDWINDOW|WS_VISIBLE,100,100,400,260,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
			CHECK(window);
			{
				vk::pageflip_presenter presenter;
				auto start = GetTickCount64();
				unsigned next = 0;
				while (GetTickCount64()-start < 10500 && IsWindow(window))
				{
					MSG msg{};
					while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
					const unsigned ms = static_cast<unsigned>(GetTickCount64()-start);
					if (ms >= next && (ms < 2000 || ms >= 3500))
					{
						submit(0,true,true);
						CHECK(presenter.start_gpu(window,width,height,&bridge));
						next += 33;
						if (next < ms) next = ms + 33;
					}
					Sleep(1);
				}
			}
			DestroyWindow(window);
			CHECK(rsx_log.samples >= 2);
		}
		vkDestroyImage(dev,src,nullptr);
		vkFreeMemory(dev,memory,nullptr);
	}
	vkDestroyCommandPool(dev,pool,nullptr);
	vkDestroyDevice(dev,nullptr);
	vkDestroyInstance(instance,nullptr);
}
