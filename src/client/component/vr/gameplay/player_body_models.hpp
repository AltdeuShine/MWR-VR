#pragma once

#include <string>
#include <string_view>

namespace vr::gameplay::player_body
{
	// The caller checks the candidate against the loaded zone and the expected skeleton.
	inline std::string model_for_hands(std::string_view hands)
	{
		if (hands == "viewhands_black_kit") return "worldbody_h1_sas_ct";
		if (hands == "viewhands_sas_woodland") return "worldbody_h1_sas_woodland";

		constexpr std::string_view suffix = "_viewhands";
		if (hands.size() <= suffix.size() || !hands.ends_with(suffix)) return {};
		std::string model(hands.substr(0, hands.size() - suffix.size()));
		model += "_viewbody";
		return model;
	}
}
