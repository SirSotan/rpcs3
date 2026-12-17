#include "../rpcs3/Emu/RSX/VK/vkutils/pageflip_clock.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>

int main()
{
	for (unsigned hz : {100u, 120u, 144u, 165u, 240u})
	{
		for (unsigned fps : {24u, 30u, 60u, 90u})
		{
			vk::pageflip_clock clock;
			unsigned left = 0, right = 0, active = 0, last_left = 0;
			for (unsigned tick = 0; tick < hz * 10; ++tick)
			{
				if (tick)
					clock.observe(tick, tick - 1, tick, tick - 1);
				const unsigned latest = tick * fps / hz;
				if (!clock.right())
				{
					if (tick < hz * 3 || tick >= hz * 6)
						active = latest;
					last_left = active;
					++left;
				}
				else
				{
					assert(active == last_left);
					++right;
				}
				if (tick >= hz * 3 && tick < hz * 6)
					assert(active < 3 * fps);
				clock.advance();
			}
			assert(left == 5 * hz && right == left && clock.corrections == 0);
			assert(active >= 9 * fps);
			std::printf("%u Hz, %u fps, 10 seconds: L=%u R=%u\n", hz, fps, left, right);
		}
	}
	vk::pageflip_clock clock;
	clock.observe(7, 100, 7, 100);
	assert(clock.right());
	clock.advance();
	clock.observe(8, 102, 8, 102);
	assert(clock.right() && clock.corrections == 2);
	clock.observe(8, 102, 9, 102);
	assert(!clock.right());
	clock.observe(8, 102, 9, 105);
	assert(clock.next == 106);
	clock.observe(1, 200, 42, 200);
	assert(clock.next == 106);
	clock.observe(0xffffffffu, 0xffffffffu, 0, 0);
	assert(clock.next == 1);
}
