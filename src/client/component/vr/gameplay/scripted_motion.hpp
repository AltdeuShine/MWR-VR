#pragma once

// MWR story rigs that throw the body around (cargoship rope descent and
// helicopter ride, crashes, falls, the coup car): the native player is linked
// to a script entity (gentity tagInfo +0x208) with weapons disabled (PS+0x390
// bit 0x80). The camera then follows the authored eye with no room-scale
// offset, and the VR arms give way to the native rig.
namespace vr::gameplay::scripted_motion
{
	int linked_parent(int entity=0) noexcept; // Immediate script parent, or -1.
	bool active() noexcept;
	// MWR cutscenes (coup car, story rigs): a script link that clamps the view
	// yaw (ps viewAngleClampRange[1] < 179). The native clamp drops the HMD yaw
	// fed through the command, which head-locked the view at the clamp edge.
	// Nonzero while such a link is active (turrets, gunship and ladders excluded).
	bool clamped_link(const void* player_state) noexcept;
	// While clamped_link, the composed camera (native rig + free head) is the
	// player's real view. Published by the camera, read by getplayerangles so
	// scripts that wait for the player to look somewhere see the head (H2 pitch
	// positive down, degrees, world). Fresh for 150 ms.
	void publish_view(float pitch, float yaw) noexcept;
	bool published_view(float& pitch, float& yaw) noexcept;
}
