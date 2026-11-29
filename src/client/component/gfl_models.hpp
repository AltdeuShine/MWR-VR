#pragma once

#include <filesystem>

namespace gfl_models
{
	// Called only when the GFL campaign is selected, before common zones load.
	void install(const std::filesystem::path& mod_directory);
}
