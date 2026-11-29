#include <std_include.hpp>
#include "gfl_campaign.hpp"
#include "gfl_models.hpp"
#include "gfl_scripts.hpp"
#include "command.hpp"
#include "console.hpp"
#include "game/game.hpp"
#include "game/scripting/array.hpp"
#include "game/scripting/execution.hpp"
#include "memory.hpp"
#include "scheduler.hpp"
#include "scripting.hpp"
#include "loader/component_loader.hpp"

#include <utils/flags.hpp>
#include <utils/hook.hpp>

namespace gfl_campaign
{
	namespace
	{
		std::optional<std::string> read_text(const std::filesystem::path& path)
		{
			std::ifstream input(path, std::ios::binary | std::ios::ate);
			const auto size = static_cast<std::streamoff>(input.tellg());
			if (size < 0 || size > 64 * 1024) return {};
			std::string text(static_cast<size_t>(size), '\0');
			input.seekg(0);
			if (!input.read(text.data(), size) || input.peek() != std::char_traits<char>::eof() || input.bad())
				return {};
			return text;
		}
	}

	bool installed()
	{
		const auto manifest = read_text(directory / "info.json");
		if (!manifest) return false;
		const auto info = nlohmann::json::parse(*manifest, nullptr, false);
		std::error_code error;
		return info.is_object() && info.contains("name") && info["name"] == "GFL"
			&& info.contains("version") && info["version"] == "1.0"
			&& std::filesystem::is_regular_file(directory / "zone/mod.ff", error)
			&& std::filesystem::is_regular_file(directory / "maps/_load.gsc", error)
			&& std::filesystem::is_regular_file(menu_path, error);
	}

	std::string read_menu()
	{
		auto source = read_text(menu_path);
		if (!source) throw std::runtime_error("GFL: could not read " + menu_path.generic_string());
		return std::move(*source);
	}

	bool selected()
	{
		const auto mod = utils::flags::get_flag("mod");
		if (!mod) return false;
		auto path = std::filesystem::path(*mod).lexically_normal();
		if (!path.has_filename()) path = path.parent_path();
		return _wcsicmp(path.c_str(), directory.lexically_normal().c_str()) == 0;
	}

	namespace
	{
		constexpr auto asset_size = 4ull << 30;
		constexpr auto script_low = 1ull << 20;
		constexpr auto script_high = script_low + memory::custom_script_mem_size;
		constexpr auto phys_low = 28ull << 30;
		constexpr auto phys_high = 12ull << 30;
		constexpr auto stream_size = 32ull << 20;

		// H1 SP PMem_Init layout from GriffinVR Bridge. H1 encodes script
		// positions relative to the LOW base, including bytecode linked in HIGH.
		void init_memory()
		{
			constexpr auto size = asset_size * 2 + script_low + script_high + phys_low + phys_high;
			auto* base = static_cast<unsigned char*>(VirtualAlloc(nullptr, size, MEM_RESERVE, PAGE_READWRITE));
			if (!base) throw std::runtime_error("GFL: could not reserve campaign asset memory.");
			auto* stream = static_cast<unsigned char*>(VirtualAlloc(nullptr, stream_size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
			if (!stream)
			{
				VirtualFree(base, 0, MEM_RELEASE);
				throw std::runtime_error("GFL: could not allocate the streaming buffer.");
			}
			*game::pmem_size = size;
			*game::pmem_buffer = base;
			auto* next = base;
			const auto set_pair = [&](game::PhysicalMemory& pool, size_t low, size_t high, int flags)
			{
				pool = {};
				auto& low_arena = pool.prim[game::PHYS_ALLOC_LOW];
				low_arena.buf = next;
				low_arena.pos = low;
				low_arena.unk1 = flags;
				next += low;
				auto& high_arena = pool.prim[game::PHYS_ALLOC_HIGH];
				high_arena.buf = next;
				high_arena.pos = high;
				high_arena.unk1 = flags;
				next += high;
			};
			set_pair(*game::g_mem, asset_size, asset_size, 0);
			set_pair(*game::g_scriptmem, script_low, script_high, 0);
			set_pair(*game::g_physmem, phys_low, phys_high, 2);
			*game::stream_buffer = stream;
			*game::stream_size = stream_size;
		}

		void check_call(uintptr_t site, uintptr_t expected)
		{
			auto* instruction = reinterpret_cast<unsigned char*>(site);
			if (*instruction != 0xe8 || utils::hook::follow_branch(instruction) != reinterpret_cast<void*>(expected))
				throw std::runtime_error("GFL: unexpected MWR campaign call site.");
		}

		void report_actor_models()
		{
			if (!game::SV_Loaded()) return;
			try
			{
				const auto actors = scripting::call<scripting::array>("getaiarray");
				for (int i = 0; i < actors.size(); ++i)
				{
					const auto value = actors.get(i);
					if (!value.is<scripting::entity>()) continue;
					const auto actor = value.as<scripting::entity>();
					const auto model = actor.get("model");
					if (model.is<std::string>())
						console::info("[GFL] Actor %u: %s\n", static_cast<unsigned>(actor.get_entity_reference().entnum),
							model.as<std::string>().c_str());
				}
			}
			catch (const std::exception& error)
			{
				console::warn("[GFL] Could not list actor models: %s\n", error.what());
			}
		}
	}

	class component final : public component_interface
	{
	public:
		void post_unpack() override
		{
			if (!selected()) return;
			if (!installed()) throw std::runtime_error(
				"GFL: extract the original Girls' Frontline 1.0 release into the game folder (mods/gfl).");

			constexpr uintptr_t pmem_init = 0x14038639C;
			constexpr uintptr_t script_limit = 0x140420252;
			constexpr uintptr_t find_script = 0x1403C7217;
			constexpr uintptr_t is_default = 0x1403C7227;
			check_call(pmem_init, 0x140420260);
			check_call(find_script, 0x1401F1120);
			check_call(is_default, 0x1401F25A0);
			constexpr unsigned char stock_limit[] = {0xc7, 0x01, 0x00, 0x00, 0x20, 0x00};
			if (std::memcmp(reinterpret_cast<const void*>(script_limit - 2), stock_limit, sizeof(stock_limit)))
				throw std::runtime_error("GFL: unexpected MWR script memory limit.");

			const auto count = gfl_scripts::prepare(directory);
			if (count != 316) throw std::runtime_error(
				"GFL: expected all 316 scripts from the original 1.0 release. Extract the complete mods/gfl folder.");
			gfl_models::install(directory);
			utils::hook::set<uint32_t>(script_limit, static_cast<uint32_t>(script_low + script_high));
			utils::hook::call(pmem_init, init_memory);
			utils::hook::call(find_script, gfl_scripts::find_script);
			utils::hook::call(is_default, gfl_scripts::is_default);
			scripting::on_shutdown(gfl_scripts::release);
			command::add("gfl_status", [] { scheduler::once(report_actor_models, scheduler::pipeline::server); });
			console::info("[GFL] Loaded %zu campaign scripts from %s.\n", count, directory.generic_string().c_str());
		}
	};
}

REGISTER_COMPONENT(gfl_campaign::component)
