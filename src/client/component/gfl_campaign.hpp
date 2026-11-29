#pragma once

#include <filesystem>

namespace gfl_campaign
{
	inline const std::filesystem::path directory{"mods/gfl"};
	inline const auto menu_path = directory / "ui_scripts/gfl_ui/main.lua";

	bool installed();
	bool selected();
	std::string read_menu();
}
