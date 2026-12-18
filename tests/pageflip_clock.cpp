#include "../rpcs3/Emu/RSX/VK/vkutils/pageflip_clock.h"
#include "../rpcs3/Emu/RSX/pageflip_controls.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>

int main()
{
	// Both defaults, independent toggles, mid-pair input, repeated pairs and restart.
	for (bool inverted : {false, true})
	{
		for (bool marked : {false, true})
		{
			using namespace rsx::pageflip;
			reset();
			pair_controls state;
			state.latch(true);
			assert(state.inverted(inverted) == inverted && state.marked(marked) == marked);
			assert(toggle(invert, inverted) == !inverted);
			state.latch(false);
			assert(state.inverted(inverted) == inverted);
			state.latch(true);
			assert(state.inverted(inverted) != inverted && state.marked(marked) == marked);
			assert(toggle(markers, marked) == !marked);
			state.latch(true);
			assert(state.inverted(inverted) != inverted && state.marked(marked) != marked);
			assert(toggle(invert, inverted) == inverted);
			assert(toggle(markers, marked) == marked);
			state.latch(true);
			assert(state.inverted(inverted) == inverted && state.marked(marked) == marked);
			toggle(invert, inverted);
			reset();
			state.latch(true);
			assert(state.inverted(inverted) == inverted);
		}
	}
	std::puts("Pageflipping session controls passed");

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
