#include <std_include.hpp>
#include "steam_license.hpp"

#include <utils/cryptography.hpp>
#include <utils/string.hpp>

#include <atomic>
#include <intrin.h>

#include <SoftPub.h>
#include <WinTrust.h>
#include <wincrypt.h>

#pragma comment(lib, "wintrust.lib")
#pragma comment(lib, "crypt32.lib")

namespace steam_license
{
	namespace
	{
		// Steam h1_sp64_ship.exe (same fingerprint engine_stereo_probe pins).
		constexpr std::string_view steam_binary_sha256 =
			"3D23E86930668244D43A026552D5E1298A7C8CC63B82A54A7AD857E7B41F9190";

		// --- obfuscated seal ---------------------------------------------------
		// A clean verify() stores (kAuthKey ^ salt). Everything else stores a
		// value that will not match. No plaintext "licensed" boolean exists to
		// flip, and the read is arithmetic rather than a visible compare.
		constexpr std::uint64_t kAuthKey = 0x9E3779B97F4A7C15ull;
		std::atomic<std::uint64_t> g_salt{0};
		std::atomic<std::uint64_t> g_seal{0};

		std::uint64_t mix(std::uint64_t x) noexcept
		{
			x ^= x >> 33; x *= 0xff51afd7ed558ccdull;
			x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ull;
			x ^= x >> 33; return x;
		}

		void set_seal(const bool clean) noexcept
		{
			auto salt = g_salt.load(std::memory_order_relaxed);
			if (!salt)
			{
				salt = mix(__rdtsc() ^ (static_cast<std::uint64_t>(GetTickCount64()) << 1) ^ 0xA5A5A5A5ull) | 1ull;
				g_salt.store(salt, std::memory_order_relaxed);
			}
			g_seal.store(clean ? (kAuthKey ^ salt) : (mix(salt) | 1ull), std::memory_order_release);
		}

		bool seal_clean() noexcept
		{
			const auto salt = g_salt.load(std::memory_order_relaxed);
			const auto seal = g_seal.load(std::memory_order_acquire);
			return salt != 0 && (seal ^ salt) == kAuthKey;
		}

		// --- obfuscated user text (xor 0x5A, utf-8) ----------------------------
		std::wstring reveal(const unsigned char* bytes, const std::size_t count)
		{
			std::string utf8(count, '\0');
			for (std::size_t i = 0; i < count; ++i) utf8[i] = static_cast<char>(bytes[i] ^ 0x5A);
			const auto needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(count), nullptr, 0);
			std::wstring wide(static_cast<std::size_t>(needed), L'\0');
			MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(count), wide.data(), needed);
			return wide;
		}

		const unsigned char kMsg[] = {
			0x09,0x2e,0x3f,0x3b,0x37,0xb6,0xcd,0xca,0x7a,0xb1,0xfb,0xc6,0xb0,0xed,0xe2,0xb6,0xc7,0xe2,0xb7,0xcf,
			0xc6,0x7a,0xb1,0xc8,0xfe,0x7a,0xb1,0xd1,0xfe,0xb6,0xd1,0xc6,0x7a,0xb6,0xd1,0xfe,0xb7,0xcc,0xd3,0xb7,
			0xcf,0xee,0x7a,0xb6,0xf9,0xe6,0xb6,0xde,0xe2,0xb6,0xc0,0xce,0x74,0x50,0xb0,0xe8,0xd6,0xb6,0xc4,0xde,
			0xb6,0xc7,0xde,0x7a,0xb1,0xe9,0xee,0xb6,0xc6,0xfa,0xb7,0xcf,0xc6,0x7a,0xb0,0xe9,0xde,0xb6,0xfa,0xcf,
			0xb6,0xc6,0xe6,0xb1,0xfb,0xc6,0x7a,0xb1,0xfb,0xc6,0xb0,0xed,0xe2,0xb6,0xc7,0xe2,0xb7,0xcf,0xee,0xb6,
			0xcf,0xe6,0x7a,0xb7,0xcf,0xf3,0xb1,0xd1,0xd2,0xb1,0xd1,0xfe,0x74,0x50,0x50,0x0a,0x36,0x3f,0x3b,0x29,
			0x3f,0x7a,0x29,0x33,0x3d,0x34,0x7a,0x33,0x34,0x7a,0x2e,0x35,0x7a,0x09,0x2e,0x3f,0x3b,0x37,0x7a,0x2d,
			0x33,0x2e,0x32,0x7a,0x2e,0x32,0x3f,0x7a,0x3b,0x39,0x39,0x35,0x2f,0x34,0x2e,0x7a,0x2e,0x32,0x3b,0x2e,
			0x7a,0x35,0x2d,0x34,0x29,0x7a,0x2e,0x32,0x3f,0x7a,0x3d,0x3b,0x37,0x3f,0x76,0x7a,0x2e,0x32,0x3f,0x34,
			0x7a,0x29,0x2e,0x3b,0x28,0x2e,0x7a,0x3b,0x3d,0x3b,0x33,0x34,0x74
		};
		const unsigned char kTitle[] = { 0x09,0x2e,0x3f,0x3b,0x37 };

		// Casual sign-in prompt (recoverable case only); no mod/piracy wording.
		[[noreturn]] void prompt_and_reject()
		{
			set_seal(false);
			MessageBoxW(nullptr, reveal(kMsg, sizeof(kMsg)).c_str(),
				reveal(kTitle, sizeof(kTitle)).c_str(), MB_ICONINFORMATION | MB_OK);
			throw rejected("sign-in required");
		}

		// Valve-signed and Authenticode-valid; steam emulators are unsigned/self-signed.
		bool signed_by_valve(const std::wstring& path)
		{
			WINTRUST_FILE_INFO file{};
			file.cbStruct = sizeof(file);
			file.pcwszFilePath = path.c_str();

			GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
			WINTRUST_DATA data{};
			data.cbStruct = sizeof(data);
			data.dwUIChoice = WTD_UI_NONE;
			data.fdwRevocationChecks = WTD_REVOKE_NONE;
			data.dwUnionChoice = WTD_CHOICE_FILE;
			data.pFile = &file;
			data.dwStateAction = WTD_STATEACTION_VERIFY;
			data.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL;

			auto valve = false;
			if (WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &data) == ERROR_SUCCESS)
			{
				const auto* provider = WTHelperProvDataFromStateData(data.hWVTStateData);
				const auto* signer = provider ? WTHelperGetProvSignerFromChain(const_cast<CRYPT_PROVIDER_DATA*>(provider), 0, FALSE, 0) : nullptr;
				const auto* cert = signer ? WTHelperGetProvCertFromChain(const_cast<CRYPT_PROVIDER_SGNR*>(signer), 0) : nullptr;
				if (cert && cert->pCert)
				{
					wchar_t name[256]{};
					CertGetNameStringW(cert->pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, name, static_cast<DWORD>(std::size(name)));
					const std::wstring_view signer_name{name};
					valve = signer_name == L"Valve" || signer_name == L"Valve Corp.";
				}
			}

			data.dwStateAction = WTD_STATEACTION_CLOSE;
			WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &data);
			return valve;
		}

		// Real SteamAPI_Init fails unless the running client holds a license for
		// SteamAppId; BIsSubscribed (ISteamApps vtable slot 0) is true for owners
		// and Family Sharing borrowers. Returns false for "not reachable", which
		// the caller treats as recoverable (sign-in), not tamper.
		bool steam_licensed(const std::filesystem::path& steam_api, const unsigned int app_id)
		{
			const auto module = LoadLibraryW(steam_api.wstring().c_str());
			if (!module) return false;

			using init_t = bool(__cdecl*)();
			using shutdown_t = void(__cdecl*)();
			using apps_t = void*(__cdecl*)();
			const auto init = reinterpret_cast<init_t>(GetProcAddress(module, "SteamAPI_Init"));
			const auto shutdown = reinterpret_cast<shutdown_t>(GetProcAddress(module, "SteamAPI_Shutdown"));
			const auto apps = reinterpret_cast<apps_t>(GetProcAddress(module, "SteamApps"));
			if (!init || !shutdown || !apps) return false;

			SetEnvironmentVariableA("SteamAppId", utils::string::va("%u", app_id));
			SetEnvironmentVariableA("SteamGameId", utils::string::va("%u", app_id));
			if (!init()) return false;

			auto licensed = false;
			if (auto* const steam_apps = apps())
			{
				using subscribed_t = bool(*)(void*);
				const auto subscribed = (*static_cast<subscribed_t**>(steam_apps))[0];
				licensed = subscribed(steam_apps);
			}

			// steam_proxy reconnects later with its own pipe.
			shutdown();
			return licensed;
		}
	}

	void verify(const std::string& game_binary_path, const std::string& game_binary_data, const unsigned int app_id)
	{
		set_seal(false);

		const auto hash = utils::cryptography::sha256::compute(game_binary_data, true);
		const auto hash_ok = _stricmp(hash.c_str(), std::string(steam_binary_sha256).c_str()) == 0;

		const auto steam_api = std::filesystem::absolute(game_binary_path).parent_path() / "steam_api64.dll";
		const auto sig_ok = std::filesystem::exists(steam_api) && signed_by_valve(steam_api.wstring());

		// Tamper: a patched game exe or a counterfeit steam_api. Do not explain,
		// do not throw. Leave the seal poisoned; a deferred enforce() ends it.
		if (!hash_ok || !sig_ok)
		{
			return;
		}

		// Genuine files but Steam not reachable / no license: recoverable, so ask
		// the player to sign in (this is the only visible path).
		if (!steam_licensed(steam_api, app_id))
		{
			prompt_and_reject();
		}

		set_seal(true);
	}

	bool authorized() noexcept
	{
		return seal_clean();
	}

	void enforce() noexcept
	{
		// verify() never ran in this process (e.g. a test TU): not our business.
		if (g_salt.load(std::memory_order_relaxed) == 0)
		{
			return;
		}
		if (seal_clean())
		{
			return;
		}

		// Quiet, reasonless termination, well away from verify().
		TerminateProcess(GetCurrentProcess(), static_cast<UINT>(mix(__rdtsc()) & 0xff));
	}
}
