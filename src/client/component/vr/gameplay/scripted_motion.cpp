#include <std_include.hpp>
#include "scripted_motion.hpp"
#include "ladder_runtime.hpp"
#include "view_aimed_weapon.hpp"
#include "game/game.hpp"
#include <utils/native_memory.hpp>
#include <atomic>
#include <chrono>
#include <cmath>

namespace vr::gameplay::scripted_motion
{
	int linked_parent(int entity) noexcept
	{
		if(entity<0 || entity>=game::ENTITYNUM_WORLD)return -1;
		const void* tag{};
		const game::gentity_s* parent{};
		if (!utils::native_memory::read_bytes(&tag, reinterpret_cast<const std::byte*>(&game::g_entities[entity]) + 0x208, sizeof(tag)) || !tag ||
		    !utils::native_memory::read_bytes(&parent, tag, sizeof(parent)) || !parent)
			return -1;
		const auto address = reinterpret_cast<std::uintptr_t>(parent), base = reinterpret_cast<std::uintptr_t>(game::g_entities.get());
		if (address < base || (address - base) % sizeof(game::gentity_s)) return -1;
		const auto index = (address - base) / sizeof(game::gentity_s);
		return index < game::ENTITYNUM_WORLD ? int(index) : -1;
	}
	bool active() noexcept
	{
		if (!game::CL_IsCgameInitialized() || view_aimed::gunship() || view_aimed::mounted()) return false;
		const int parent = linked_parent();
		if (parent < 0 || parent == ladders::owned_carrier()) return false;
		const auto* ps = game::CG_GetPredictedPlayerState(0);
		std::uint32_t weapon_flags{};
		return ps && utils::native_memory::read_bytes(&weapon_flags, reinterpret_cast<const std::byte*>(ps) + 0x390, sizeof(weapon_flags)) &&
		       (weapon_flags & 0x80);
	}
	bool clamped_link(const void* const player_state) noexcept
	{
		if (!player_state || !game::CL_IsCgameInitialized() || view_aimed::gunship() || view_aimed::mounted()) return false;
		const int parent = linked_parent();
		if (parent < 0 || parent == ladders::owned_carrier()) return false;
		const auto* ps = static_cast<const game::playerState_s*>(player_state);
		const float range = ps->viewAngleClampRange[1];
		return std::isfinite(range) && range >= 0.f && range < 179.f;
	}
	namespace
	{
		std::atomic<float> view_pitch{}, view_yaw{};
		std::atomic<std::int64_t> view_at{};
		std::int64_t now_ms() noexcept
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(
				std::chrono::steady_clock::now().time_since_epoch()).count();
		}
	}
	void publish_view(const float pitch, const float yaw) noexcept
	{
		if (!std::isfinite(pitch) || !std::isfinite(yaw)) return;
		view_pitch.store(pitch); view_yaw.store(yaw);
		view_at.store(now_ms(), std::memory_order_release);
	}
	bool published_view(float& pitch, float& yaw) noexcept
	{
		const auto at = view_at.load(std::memory_order_acquire), age = now_ms() - at;
		if (!at || age < 0 || age > 150) return false;
		pitch = view_pitch.load(); yaw = view_yaw.load();
		return true;
	}
}
