#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <wrl/client.h>
#include <cstdio>
#include <thread>
#include <mutex>
#include <vector>

// Standalone Windows smoke test. Use neutral pixels in both eyes to avoid flashes.
struct test_log
{
	template <typename... Args>
	void notice(const char* format, Args... args)
	{
		std::printf(format, args...);
		std::puts("");
	}
	template <typename... Args> void warning(const char* format, Args... args) { notice(format, args...); }
	template <typename... Args> void error(const char* format, Args... args) { notice(format, args...); }
} rsx_log;

static DWORD test_wait(HANDLE handle, DWORD timeout)
{
	static thread_local unsigned tick = 0;
	const DWORD result = WaitForSingleObject(handle, timeout);
	if (result == WAIT_OBJECT_0 && ++tick <= 450 && tick % 150 == 0)
		Sleep(27);
	return result;
}

#ifdef PAGEFLIP_INJECT_STALLS
#define WaitForSingleObject test_wait
#endif
#include "../rpcs3/Emu/RSX/VK/vkutils/pageflip_presenter.hpp"
#ifdef PAGEFLIP_INJECT_STALLS
#undef WaitForSingleObject
#endif

int main()
{
	HWND window = CreateWindowExW(0, L"STATIC", L"RPCS3 - DXGI test", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
		100, 100, 400, 260, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
	if (!window)
		return 1;

	for (unsigned width : {1280u, 1920u})
	{
		const unsigned height = width * 9 / 16;
		vk::pageflip_presenter presenter;
		std::vector<unsigned> pair(width * height * 2, 0xff303030);
		const auto start = GetTickCount64();
		unsigned next = 0;
		while (GetTickCount64() - start < 10500 && IsWindow(window))
		{
			MSG msg{};
			while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
			{
				TranslateMessage(&msg);
				DispatchMessageW(&msg);
			}
			const auto ms = static_cast<unsigned>(GetTickCount64() - start);
			if (ms >= next && (ms < 2000 || ms >= 3500))
			{
				if (!presenter.publish(window, width, height, pair.data(), ms < 10200, ms > 3500, false))
					return 2;
				next = ms + 33;
			}
			Sleep(1);
		}
		if (!IsWindow(window))
			return 3;
	}
	DestroyWindow(window);
}
