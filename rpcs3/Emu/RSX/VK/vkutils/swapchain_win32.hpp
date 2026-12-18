#pragma once

#include "swapchain_core.h"
#include "util/logs.hpp"
#include "Emu/system_config.h"
#include "pageflip_presenter.hpp"

namespace vk
{
#if defined(_WIN32)
	class swapchain_WIN32 : public native_swapchain_base
	{
		HDC hDstDC = NULL;
		HDC hSrcDC = NULL;
		HBITMAP hDIB = NULL;
		LPVOID hPtr = NULL;

	public:
		swapchain_WIN32(physical_device& gpu, u32 present_queue, u32 graphics_queue, u32 transfer_queue, VkFormat format = VK_FORMAT_B8G8R8A8_UNORM)
			: native_swapchain_base(gpu, present_queue, graphics_queue, transfer_queue, format)
		{}

		~swapchain_WIN32() {}

		bool init() override
		{
			if (hDIB || hSrcDC)
				destroy(false);

			RECT rect;
			GetClientRect(window_handle, &rect);
			m_width = rect.right - rect.left;
			m_height = rect.bottom - rect.top;

			if (m_width == 0 || m_height == 0)
			{
				rsx_log.error("Invalid window dimensions %d x %d", m_width, m_height);
				return false;
			}

			BITMAPINFO bitmap = {};
			bitmap.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
			bitmap.bmiHeader.biWidth = m_width;
			bitmap.bmiHeader.biHeight = m_height * -1;
			bitmap.bmiHeader.biPlanes = 1;
			bitmap.bmiHeader.biBitCount = 32;
			bitmap.bmiHeader.biCompression = BI_RGB;

			hSrcDC = CreateCompatibleDC(hDstDC);
			hDIB = CreateDIBSection(hSrcDC, &bitmap, DIB_RGB_COLORS, &hPtr, NULL, 0);
			SelectObject(hSrcDC, hDIB);
			init_swapchain_images(dev, 3);
			return true;
		}

		void create(display_handle_t& handle) override
		{
			window_handle = handle;
			hDstDC = GetDC(handle);
		}

		void destroy(bool full = true) override
		{
			DeleteObject(hDIB);
			DeleteDC(hSrcDC);
			hDIB = NULL;
			hSrcDC = NULL;

			swapchain_images.clear();

			if (full)
			{
				ReleaseDC(window_handle, hDstDC);
				hDstDC = NULL;

				dev.destroy();
			}
		}

		VkResult present(VkSemaphore /*semaphore*/, u32 image) override
		{
			auto& src = swapchain_images[image];
			GdiFlush();

			if (hSrcDC)
			{
				memcpy(hPtr, src.second->get_pixels(), src.second->get_required_memory_size());
				BitBlt(hDstDC, 0, 0, m_width, m_height, hSrcDC, 0, 0, SRCCOPY);
				src.second->free_pixels();
			}

			src.first = false;
			return VK_SUCCESS;
		}
	};

	class swapchain_pageflip final : public native_swapchain_base
	{
		std::unique_ptr<pageflip_gpu> bridge;
		std::unique_ptr<pageflip_presenter> presenter;
		bool force_cpu = false;

		void copy_gpu(command_buffer& cmd, u32 index, bool first, bool last)
		{
			auto& src = swapchain_images[index].second;
			src->change_layout(cmd, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
			bridge->copy(cmd, cmd.get_queue_family(), src->value, first, last, cmd.acquire_keyed, cmd.release_keyed);
			src->change_layout(cmd, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		}
		bool pair_ready = false;

	public:
		using native_swapchain_base::native_swapchain_base;

		void create(display_handle_t& handle) override { window_handle = handle; }
		bool sequential() const override { return true; }
		bool gpu_pageflip() const override { return bridge != nullptr; }

		bool init() override
		{
			destroy(false);
			if (!m_width || !m_height)
				return false;
			if (!force_cpu && dev.pageflip_interop())
			{
				bridge = std::make_unique<pageflip_gpu>();
				if (!bridge->init(dev.gpu(), dev, m_width, m_height))
					bridge.reset();
			}
			if (bridge)
				rsx_log.notice("Pageflip: GPU sharing enabled (Vulkan -> D3D11), %ux%u", m_width, m_height);
			else
				rsx_log.warning("Pageflip: using CPU readback fallback");
			init_swapchain_images(dev, 3);
			presenter = std::make_unique<pageflip_presenter>();
			return true;
		}

		void destroy(bool full = true) override
		{
			presenter.reset();
			bridge.reset();
			swapchain_images.clear();
			pair_ready = false;
			if (full)
				dev.destroy();
		}

		void capture_left(command_buffer& cmd, u32 index) override
		{
			if (bridge)
				copy_gpu(cmd, index, true, false);
			else
				swapchain_images[index].second->do_dma_transfer(cmd);
			pair_ready = true;
		}

		void end_frame(command_buffer& cmd, u32 index) override
		{
			if (bridge)
			{
				copy_gpu(cmd, index, !pair_ready, true);
				return;
			}
			swapchain_images[index].second->do_dma_transfer(cmd, pair_ready ? 1 : 0);
			VkMemoryBarrier barrier{};
			barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
			barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
			barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
			vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
				0, 1, &barrier, 0, nullptr, 0, nullptr);
		}

		VkResult present(VkSemaphore, u32 index) override
		{
			auto& src = swapchain_images[index];
			const bool invert = g_cfg.video.pageflip_invert.get();
			const bool markers = g_cfg.video.pageflip_diagnostic.get();
			bool ok;
			if (bridge)
			{
				bridge->publish(pair_ready, invert, markers);
				ok = presenter->start_gpu(window_handle, m_width, m_height, bridge.get());
				force_cpu = !ok;
			}
			else
			{
				ok = presenter->publish(window_handle, m_width, m_height, src.second->get_pixels(), pair_ready, invert, markers);
				src.second->free_pixels();
			}
			src.first = false;
			pair_ready = false;
			return ok ? VK_SUCCESS : VK_ERROR_OUT_OF_DATE_KHR;
		}
	};

	using swapchain_NATIVE = swapchain_WIN32;

	[[maybe_unused]] static
	VkSurfaceKHR make_WSI_surface(VkInstance vk_instance, display_handle_t window_handle, WSI_config* /*config*/)
	{
		HINSTANCE hInstance = NULL;
		VkSurfaceKHR result = VK_NULL_HANDLE;

		VkWin32SurfaceCreateInfoKHR createInfo = {};
		createInfo.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
		createInfo.hinstance = hInstance;
		createInfo.hwnd = window_handle;
		CHECK_RESULT(vkCreateWin32SurfaceKHR(vk_instance, &createInfo, NULL, &result));
		return result;
	}
#endif
}
