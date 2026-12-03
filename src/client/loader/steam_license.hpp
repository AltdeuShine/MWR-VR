#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>

namespace steam_license
{
	// Thrown after the (recoverable) sign-in prompt was already shown. Tamper
	// failures do not throw here; they are handled later and out of sight.
	class rejected final : public std::runtime_error
	{
	public:
		using std::runtime_error::runtime_error;
	};

	// Admits only the Steam release of MWR: the untouched Steam h1_sp64_ship.exe,
	// Valve's signed steam_api64.dll beside it, and a Steam session that holds a
	// license for the app (owner or Family Sharing).
	//
	// Recoverable states (Steam off / logged out / no license) show a sign-in
	// prompt and throw rejected. Tamper states (patched exe, fake steam_api)
	// stay silent and poison the seal instead, so the failure surfaces far from
	// here. Call enforce() / authorized() from several places to read the seal.
	void verify(const std::string& game_binary_path, const std::string& game_binary_data, unsigned int app_id);

	// Reads the seal set by verify(). True only after a clean verify().
	[[nodiscard]] bool authorized() noexcept;

	// If the seal is not clean, ends the process without a visible reason.
	// Meant to be scattered and deferred, never called right next to verify().
	void enforce() noexcept;
}
