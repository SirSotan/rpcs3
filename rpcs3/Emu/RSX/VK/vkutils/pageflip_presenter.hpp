#pragma once

#include "pageflip_clock.h"
#include "../../pageflip_controls.h"

#include <d3d11.h>
#include <dxgi1_3.h>
#include <wrl/client.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>
#include <cstring>
#ifdef VK_KHR_win32_keyed_mutex
#include "pageflip_gpu.hpp"
#endif

#ifdef _MSC_VER
#pragma comment(lib, "d3d11.lib")
#endif

namespace vk
{
	// The presentation thread owns all DXGI and immediate-context calls.
	// No Vulkan mapping, fence or renderer pointer crosses the mailbox.
	class pageflip_presenter
	{
		struct frame
		{
			std::vector<std::uint32_t> pixels;
			bool stereo = false;
			bool invert = false;
			bool markers = false;
		};

		std::mutex mutex;
		frame pending;
		frame staging;
		bool ready = false;
		std::atomic<bool> stopping{false};
		std::atomic<bool> failed{false};
		std::thread worker;
#ifdef VK_KHR_win32_keyed_mutex
		pageflip_gpu* gpu = nullptr;
#endif

		static void mark(std::uint32_t* pixels, UINT width, UINT height, bool right)
		{
			const char* glyph = right ? "111101111110101" : "100100100100111";
			for (UINT y = 0; y < 56 && y < height; ++y)
			{
				for (UINT x = 0; x < 40 && x < width; ++x)
				{
					const bool ink = x >= 8 && x < 32 && y >= 8 && y < 48 &&
						glyph[(y / 8 - 1) * 3 + x / 8 - 1] == '1';
					pixels[y * width + x] = ink ? 0xffffffffu : 0xff000000u;
				}
			}
		}

		HRESULT run(HWND window, UINT width, UINT height)
		{
			using Microsoft::WRL::ComPtr;
			ComPtr<ID3D11Device> device;
			ComPtr<ID3D11DeviceContext> context;
			ComPtr<IDXGIDevice> dxgi;
			ComPtr<IDXGIAdapter> adapter;
			ComPtr<IDXGIFactory2> factory;
			ComPtr<IDXGISwapChain1> chain;
			ComPtr<IDXGISwapChain2> timed;
			ComPtr<ID3D11Texture2D> back;
			ComPtr<ID3D11Texture2D> eyes[2];

			HRESULT hr = S_OK;
#ifdef VK_KHR_win32_keyed_mutex
			if (gpu)
			{
				device = gpu->d3d();
				device->GetImmediateContext(&context);
			}
			else
#endif
			hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
				nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context);
			if (FAILED(hr) || FAILED(hr = device.As(&dxgi)) || FAILED(hr = dxgi->GetAdapter(&adapter)) ||
				FAILED(hr = adapter->GetParent(IID_PPV_ARGS(&factory))))
				return hr;

			DXGI_SWAP_CHAIN_DESC1 desc{};
			desc.Width = width;
			desc.Height = height;
			desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
			desc.SampleDesc.Count = 1;
			desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
			desc.BufferCount = 2;
			desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
			desc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
			if (FAILED(hr = factory->CreateSwapChainForHwnd(device.Get(), window, &desc, nullptr, nullptr, &chain)) ||
				FAILED(hr = chain.As(&timed)) || FAILED(hr = timed->SetMaximumFrameLatency(1)) ||
				FAILED(hr = chain->GetBuffer(0, IID_PPV_ARGS(&back))))
				return hr;

			factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
			D3D11_TEXTURE2D_DESC texture{};
			back->GetDesc(&texture);
			texture.MiscFlags = 0;
			texture.BindFlags = 0;
			for (auto& eye : eyes)
			{
				if (FAILED(hr = device->CreateTexture2D(&texture, nullptr, &eye)))
					return hr;
			}

			// Keep both cached eye images clean. F9 can then hide the marker
			// immediately even when the game has stopped producing frames.
			ComPtr<ID3D11Texture2D> labels[2];
			texture.Width = 40;
			texture.Height = 56;
			texture.Usage = D3D11_USAGE_IMMUTABLE;
			texture.BindFlags = D3D11_BIND_SHADER_RESOURCE;
			for (UINT i = 0; i < 2; ++i)
			{
				std::uint32_t glyph[40 * 56]{};
				mark(glyph, 40, 56, i != 0);
				const D3D11_SUBRESOURCE_DATA data{glyph, 160, 0};
				if (FAILED(hr = device->CreateTexture2D(&texture, &data, &labels[i])))
					return hr;
			}

			const HANDLE latency = timed->GetFrameLatencyWaitableObject();
			if (!latency)
				return E_FAIL;

			frame active;
			pageflip_clock clock;
			::rsx::pageflip::pair_controls controls;
			bool loaded = false;
			bool feedback = false;
			UINT unverified = 0;
			UINT submitted = 0;
			UINT pairs = 0;
			UINT repeats = 0;
			UINT previous = 0;
			UINT previous_id = 0;
			UINT phase_errors = 0;
			UINT verified = 0;
			struct sample
			{
				UINT id = 0;
				bool phase = false;
				bool stereo = false;
			};
			sample history[16]{};
			UINT missed = 0;
			ULONGLONG start = GetTickCount64();
			UINT presents = 0;
			hr = S_OK;
			while (!stopping.load())
			{
				if (IsIconic(window) || !IsWindowVisible(window))
				{
					Sleep(30);
					continue;
				}

				const DWORD wait = WaitForSingleObject(latency, 100);
				if (wait == WAIT_TIMEOUT)
				{
					if (FAILED(hr = device->GetDeviceRemovedReason()))
						break;
					continue;
				}
				if (wait != WAIT_OBJECT_0)
				{
					hr = E_FAIL;
					break;
				}

				DXGI_FRAME_STATISTICS stats{};
				const HRESULT status = chain->GetFrameStatistics(&stats);
				const bool valid = status == S_OK && stats.PresentCount && submitted - stats.PresentCount <= 8;
				if (valid)
				{
					if (stats.PresentCount != previous_id)
					{
						const UINT elapsed = stats.PresentRefreshCount - previous;
						const UINT count = stats.PresentCount - previous_id;
						if (previous_id && count < 1024 && elapsed < 1024 && elapsed > count)
							missed += elapsed - count;

						const auto& shown = history[stats.PresentCount % 16];
						if (shown.id == stats.PresentCount && shown.stereo)
						{
							++verified;
							if (shown.phase != ((stats.PresentRefreshCount & 1) != 0))
								++phase_errors;
						}
						previous_id = stats.PresentCount;
						previous = stats.PresentRefreshCount;
					}
					clock.observe(stats.PresentCount, stats.PresentRefreshCount, submitted, stats.SyncRefreshCount);
					feedback = true;
					unverified = 0;
				}
				else
				{
					if (++unverified == 12)
						rsx_log.warning("Pageflip: DXGI feedback unavailable (0x%x), phase unverified", static_cast<UINT>(status));
					feedback = false;
					previous_id = 0;
				}

				controls.latch(!loaded || !clock.right());

				// Replace both eyes together, only at the start of a physical cycle.
				bool upload = false;
#ifdef VK_KHR_win32_keyed_mutex
				if (gpu && (!loaded || !clock.right()))
				{
					const auto deadline = GetTickCount64() + 2000;
					do
					{
						hr = gpu->consume(context.Get(), eyes[0].Get(), eyes[1].Get(), active.stereo, active.invert, active.markers);
						if (hr != S_FALSE || loaded || stopping.load())
							break;
						Sleep(1);
					} while (GetTickCount64() < deadline);
					if (FAILED(hr) || (!loaded && hr == S_FALSE))
					{
						hr = E_FAIL;
						break;
					}
					if (hr == S_OK)
					{
						loaded = true;
						++pairs;
					}
					else
						++repeats;
				}
				else if (!gpu)
#endif
				if (!loaded || !clock.right())
				{
					std::lock_guard lock(mutex);
					if (ready)
					{
						std::swap(active, pending);
						ready = false;
						upload = true;
					}
				}
				if (upload)
				{
					for (UINT i = 0; i < (active.stereo ? 2u : 1u); ++i)
						context->UpdateSubresource(eyes[i].Get(), 0, nullptr, active.pixels.data() + i * width * height, width * 4, 0);
					loaded = true;
					++pairs;
				}
				else if (!clock.right()
#ifdef VK_KHR_win32_keyed_mutex
					&& !gpu
#endif
				)
				{
					++repeats;
				}

				if (!loaded)
					break;

				// Start in mono while the first statistics arrive. On systems without
				// feedback, retain paced alternation but report it as unverified.
				const bool alternate = active.stereo && (feedback || unverified >= 12);
				const bool right = alternate && (clock.right() != controls.inverted(active.invert));
				context->CopyResource(back.Get(), eyes[right ? 1 : 0].Get());
				if (active.stereo && controls.marked(active.markers))
				{
					const D3D11_BOX box{0, 0, 0, width < 40 ? width : 40, height < 56 ? height : 56, 1};
					context->CopySubresourceRegion(back.Get(), 0, 0, 0, 0, labels[right ? 1 : 0].Get(), 0, &box);
				}
				hr = chain->Present(1, 0);
				if (FAILED(hr))
					break;
				if (hr == DXGI_STATUS_OCCLUDED)
				{
					while (!stopping.load() && chain->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED)
						Sleep(50);
					continue;
				}

				if (FAILED(chain->GetLastPresentCount(&submitted)))
					++submitted;
				history[submitted % 16] = {submitted, clock.right(), alternate};
				clock.advance();
				++presents;
				const auto now = GetTickCount64();
				if (now - start >= 5000)
				{
					rsx_log.notice("Pageflip: %u presents in %u ms, %u updates, %u repeats, %u refresh gaps, %u phase corrections, %u/%u stereo phase errors, feedback=%u",
						presents, static_cast<UINT>(now - start), pairs, repeats, missed, clock.corrections, phase_errors, verified, static_cast<UINT>(feedback));
					presents = pairs = repeats = missed = clock.corrections = phase_errors = verified = 0;
					start = now;
				}
			}
			CloseHandle(latency);
			context->ClearState();
			context->Flush();
			return hr;
		}

	public:
		~pageflip_presenter()
		{
			stopping = true;
			if (worker.joinable())
				worker.join();
		}

		bool publish(HWND window, UINT width, UINT height, const void* src, bool stereo, bool invert, bool markers)
		{
			if (failed.load())
				return false;

			const std::size_t area = static_cast<std::size_t>(width) * height;
			staging.pixels.resize(area * (stereo ? 2 : 1));
			std::memcpy(staging.pixels.data(), src, staging.pixels.size() * sizeof(std::uint32_t));
			staging.stereo = stereo;
			staging.invert = invert;
			staging.markers = markers;
			{
				std::lock_guard lock(mutex);
				std::swap(staging, pending);
				ready = true;
			}

			return start(window, width, height);
		}

#ifdef VK_KHR_win32_keyed_mutex
		bool start_gpu(HWND window, UINT width, UINT height, pageflip_gpu* bridge)
		{
			if (!worker.joinable())
				gpu = bridge;
			return !failed.load() && start(window, width, height);
		}
#endif

	private:
		bool start(HWND window, UINT width, UINT height)
		{
			if (!worker.joinable())
			{
				worker = std::thread([this, window, width, height]
				{
					const HRESULT result = run(window, width, height);
					if (FAILED(result))
					{
						rsx_log.error("Pageflip: DXGI failed (0x%x)", static_cast<UINT>(result));
						failed = true;
					}
				});
			}
			return true;
		}
	};
}
