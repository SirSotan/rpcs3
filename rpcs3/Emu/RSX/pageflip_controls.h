#pragma once

#include <atomic>

namespace rsx::pageflip
{
	// Session overrides relative to the per-game settings. Only the game
	// window writes this word. The presenter samples it once per eye pair.
	inline constexpr unsigned invert = 1;
	inline constexpr unsigned markers = 2;
	inline std::atomic<unsigned> overrides{0};

	inline void reset()
	{
		overrides.store(0, std::memory_order_relaxed);
	}

	inline bool toggle(unsigned flag, bool configured)
	{
		const auto previous = overrides.fetch_xor(flag, std::memory_order_relaxed);
		return configured != ((previous & flag) == 0);
	}

	struct pair_controls
	{
		unsigned mask = 0;

		void latch(bool start_of_pair)
		{
			if (start_of_pair)
				mask = overrides.load(std::memory_order_relaxed);
		}

		bool inverted(bool configured) const { return configured != ((mask & invert) != 0); }
		bool marked(bool configured) const { return configured != ((mask & markers) != 0); }
	};
}
