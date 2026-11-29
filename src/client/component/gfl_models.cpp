#include <std_include.hpp>
#include "gfl_models.hpp"
#include "gfl_model_zone.hpp"
#include "console.hpp"
#include "game/game.hpp"
#include <array>
#include <utils/hook.hpp>
#include <utils/string.hpp>

namespace gfl_models
{
	namespace
	{
		constexpr char zone_name[] = "overlord_gfl_models";
		// GFL 1.0 release and the corresponding native zone produced by LZ4 1.9.4.
		constexpr char source_digest[] = "9D1829F19C545175DD655AB422D87ADCAF1DDB66475375BFC4327EEED77C45DC";
		constexpr char cache_digest[] = "DF5A907BB8D5A871AFD4408CC7DA360F30157279BE3A529F4C7BB0A69C3EA7D8";
		constexpr std::uint64_t source_size = 275446784, cache_size = 393158192, decoded_size = 1329952983;

		bool matches(std::ifstream& input, std::uint64_t size, std::string_view digest)
		{
			if (!input || input.tellg() != static_cast<std::streamoff>(size)) return false;
			input.seekg(0);
			hash_state state{};
			sha256_init(&state);
			std::array<unsigned char, 65536> block{};
			while (input)
			{
				input.read(reinterpret_cast<char*>(block.data()), block.size());
				sha256_process(&state, block.data(), static_cast<unsigned long>(input.gcount()));
			}
			if (input.bad() || !input.eof()) return false;
			std::array<unsigned char, 32> hash{};
			sha256_done(&state, hash.data());
			input.clear();
			input.seekg(0);
			return digest == utils::string::dump_hex({reinterpret_cast<const char*>(hash.data()), hash.size()}, "");
		}

		bool valid_cache(const std::filesystem::path& path)
		{
			std::ifstream input(path, std::ios::binary | std::ios::ate);
			return matches(input, cache_size, cache_digest);
		}

		void prepare_cache(const std::filesystem::path& mod_directory)
		{
			std::ifstream input(mod_directory / "zone/mod.ff", std::ios::binary | std::ios::ate);
			if (!matches(input, source_size, source_digest))
				throw std::runtime_error("GFL: expected the original 1.0 mods/gfl/zone/mod.ff. Extract it from h1-mod-gfl.zip.");
			const auto cache = std::filesystem::path("zone") / (std::string(zone_name) + ".ff");
			if (valid_cache(cache)) return;

			console::info("[GFL] Preparing the campaign model cache.\n");
			auto temporary = cache;
			temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
			const auto cleanup = gsl::finally([&] { std::error_code ignored; std::filesystem::remove(temporary, ignored); });
			{
				std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
				if (!output) throw std::runtime_error("GFL: cannot create the model cache in the game's zone folder.");
				convert_zone(input, output, source_size, decoded_size);
				output.close();
				if (!output) throw std::runtime_error("GFL: incomplete model cache. Check free space in the game's zone folder.");
			}
			if (!valid_cache(temporary)) throw std::runtime_error("GFL: the generated model cache failed verification.");
			if (!MoveFileExW(temporary.c_str(), cache.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) &&
				!valid_cache(cache)) throw std::runtime_error("GFL: cannot publish the model cache in the game's zone folder.");
		}

		void load_common(game::XZoneInfo* zones, unsigned count, game::DBSyncMode mode)
		{
			game::XZoneInfo models{zone_name, game::DB_ZONE_COMMON | game::DB_ZONE_CUSTOM, 0};
			game::DB_LoadXAssets(&models, 1, game::DB_LOAD_ASYNC);
			game::DB_LoadXAssets(zones, count, mode);
		}

		void skip_companion_zones(utils::hook::assembler& a)
		{
			const auto custom = a.new_label();
			a.test(ebp, game::DB_ZONE_CUSTOM);
			a.jnz(custom);
			a.mov(r8d, 9);
			a.mov(rdx, 0x140782210);
			a.jmp(0x1401F4006);
			a.bind(custom);
			a.and_(ebp, ~game::DB_ZONE_CUSTOM);
			a.jmp(0x1401F4023);
		}
	}

	void install(const std::filesystem::path& mod_directory)
	{
		const auto common_call = reinterpret_cast<unsigned char*>(0x1405634AA);
		constexpr unsigned char zone_builder[]{0x41,0xb8,0x09,0,0,0,0x48,0x8d,0x15,0x0a,0xe2,0x58,0x00};
		if (*common_call != 0xe8 || utils::hook::follow_branch(common_call) != reinterpret_cast<void*>(0x1401F31E0) ||
			std::memcmp(reinterpret_cast<const void*>(0x1401F3FF9), zone_builder, sizeof(zone_builder)))
			throw std::runtime_error("GFL: unexpected H1 single-player zone loader.");
		prepare_cache(mod_directory);
		utils::hook::jump(0x1401F3FF9, utils::hook::assemble(skip_companion_zones), true);
		utils::hook::call(0x1405634AA, load_common);
	}
}
