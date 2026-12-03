#include <std_include.hpp>
#include "loader/component_loader.hpp"
#include "loader/steam_license.hpp"
#include "scheduler.hpp"

#include <intrin.h>

// Deferred, scattered readers of the license seal set in main() by
// steam_license::verify(). None of them sits next to the check, and each only
// re-reads the startup decision (it never re-queries Steam), so a legit session
// is never interrupted mid-play. A cracked copy that patched out the startup
// exit still trips one of these a little while in, far from the cause.
namespace
{
	std::uint64_t jitter(const std::uint64_t lo, const std::uint64_t span)
	{
		return lo + (__rdtsc() % (span ? span : 1));
	}

	class component final : public component_interface
	{
	public:
		void post_unpack() override
		{
			using namespace std::chrono;

			// A few one-shot reads at irregular times after load.
			scheduler::once(steam_license::enforce, scheduler::async, milliseconds(jitter(7000, 4000)));
			scheduler::once(steam_license::enforce, scheduler::main, milliseconds(jitter(18000, 9000)));
			scheduler::once(steam_license::enforce, scheduler::async, milliseconds(jitter(41000, 15000)));

			// And a slow heartbeat for the rest of the session.
			scheduler::loop([]
			{
				steam_license::enforce();
			}, scheduler::async, seconds(90));
		}
	};
}

REGISTER_COMPONENT(component)
