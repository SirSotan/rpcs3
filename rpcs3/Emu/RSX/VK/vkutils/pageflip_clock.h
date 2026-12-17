#pragma once

#include <cstdint>

namespace vk
{
	// Refresh and present counters wrap independently. Only use differences
	// within the small window covered by recent DXGI statistics.
	struct pageflip_clock
	{
		using count = std::uint32_t;
		count next = 0;
		count corrections = 0;

		void observe(count displayed, count refresh, count submitted, count current_refresh)
		{
			const count queued = submitted - displayed;
			if (queued > 8)
				return;

			const count age = current_refresh - refresh;
			const count target = refresh + 1 + (age < 1024 && age > queued ? age : queued);
			if ((target ^ next) & 1)
				++corrections;
			next = target;
		}

		bool right() const { return (next & 1) != 0; }
		void advance() { ++next; }
	};
}
