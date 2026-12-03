#include "component/vr/gameplay/mounted_hand_aim.hpp"
#include "component/vr/gameplay/native_viewmodel_policy.hpp"
#include <cassert>
#include <iostream>

namespace
{
	vr::head_pose_bridge::spatial_frame spatial;
	vr::head_pose_bridge::status tracking;
}
namespace vr::head_pose_bridge
{
	bool get_spatial_frame(spatial_frame& out) noexcept {out=spatial;return true;}
	status get_status() noexcept {return tracking;}
}
int main()
{
	using namespace vr;
	// The turret owns its hands even with a retained personal/native weapon.
	const gameplay::weapons::hold retained{101,7,hand::right};
	assert(!gameplay::hands::model_pose_owner(retained,true,true).weapon);
	assert(gameplay::hands::model_pose_owner(retained,false,true).id()==retained.id());
	assert(gameplay::hands::model_pose_owner(retained,true,false).id()==retained.id());
	spatial.reference.orientation=pose_filter::identity;spatial.generation=1;spatial.units_per_meter=39.37f;
	const auto near=[](float a,float b){return std::abs(std::remainder(a-b,360.f))<.01f;};
	for(float heading:{0.f,45.f,179.f,-179.f})
	{
		const float angle=heading/gameplay::mounted_hand_aim::degrees,c=std::cos(angle),s=std::sin(angle);
		tracking.local_orientation={{{c,s,0},{-s,c,0},{0,0,1}}};
		// Hands on the fixed handles: 40 cm ahead of and 30 cm below the head.
		tracking.local_position_units={(.4f-.4f*c)*39.37f,-.4f*s*39.37f,1.6f*39.37f};
		controller_input::frame input;input.focused=true;input.reference_generation=1;
		for(unsigned h=0;h<2;++h){input.grip[h].valid=true;input.grip[h].tracking.position_meters={h?.2f:-.2f,1.3f,-.4f};}
		gameplay::mounted_hand_aim::state aim;std::array<float,2> out{};
		assert(aim.update(input,true,out) && near(out[1],heading));
		assert(aim.update(input,true,out) && near(out[1],heading));
		// Move both hands to the left relative to the acquired heading.
		const auto rest=input;
		for(auto& hand:input.grip){hand.tracking.position_meters[0]-=c*.1f;hand.tracking.position_meters[2]+=s*.1f;}
		assert(aim.update(input,true,out));
		// Rear grips move left of the pivot; the muzzle points right of it.
		assert(std::remainder(out[1]-heading,360.f)<-10.f);
		input=rest;
		for(auto& hand:input.grip){hand.tracking.position_meters[0]+=c*.1f;hand.tracking.position_meters[2]-=s*.1f;}
		assert(aim.update(input,true,out));
		assert(std::remainder(out[1]-heading,360.f)>10.f);
		const float held=out[1];input.grip[0].valid=false;
		assert(aim.update(input,true,out) && near(out[1],held));
		assert(aim.update(input,true,out) && near(out[1],held));
		input.grip[0].valid=true;input.grip[0].tracking.position_meters[0]-=.5f;
		assert(aim.update(input,true,out) && near(out[1],held));
		assert(!aim.update(input,false,out));
	}
	tracking.local_orientation=pose_filter::identity;tracking.local_position_units={0,0,1.6f*39.37f};
	controller_input::frame input;input.focused=true;input.reference_generation=1;
	for(auto& hand:input.grip){hand.valid=true;hand.tracking.position_meters={0,1.3f,-.4f};}
	gameplay::mounted_hand_aim::state aim;std::array<float,2> out{};
	assert(aim.update(input,true,out));
	for(auto& hand:input.grip)hand.tracking.position_meters[1]-=.1f;
	assert(aim.update(input,true,out) && out[0]>10.f && near(out[1],0));
	assert(near(aim.pitch_step(5,out[0]),5));
	assert(near(aim.pitch_step(5,out[0]+3),2));
	// Entry binds the fixed handles absolutely (user): hands on them aim at the
	// centre, hands held 10 cm aside aim aside at once, wherever the head is.
	for(float side:{-.6f,0.f,.6f})
	{
		tracking.local_position_units={.2f*39.37f,-side*39.37f,.1f*39.37f};
		tracking.local_orientation={{{.8660254f,0,-.5f},{0,1,0},{.5f,0,.8660254f}}};
		input.focused=true;input.reference_generation=spatial.generation;
		for(unsigned h=0;h<2;++h)
		{
			input.grip[h].valid=true;
			input.grip[h].tracking.position_meters={side+(h?.2f:-.2f),-.2f,-.6f};
		}
		gameplay::mounted_hand_aim::state centered;
		assert(centered.update(input,true,out,553) && near(out[0],0) && near(out[1],0));
		const auto neutral=centered.neutral_center(),correction=centered.hand_offset();
		assert(std::abs(neutral[0]-.6f)<.001f && std::abs(neutral[1]+side)<.001f && std::abs(neutral[2]+.2f)<.001f);
		for(float x:correction)assert(std::abs(x)<.001f);
		assert(centered.take_entry() && near(centered.neutral_aim()[1],0));
		for(auto& hand:input.grip)hand.tracking.position_meters[0]+=.1f;
		assert(centered.update(input,true,out,553) && near(out[1],11.309932f));
		// Looking/moving the head later must never move the fixed input rig.
		tracking.local_position_units={100,200,300};tracking.local_orientation=pose_filter::identity;
		assert(centered.update(input,true,out,553) && near(out[1],11.309932f));
		assert(centered.neutral_center()==neutral && centered.hand_offset()==correction);
		input.focused=false;for(auto& hand:input.grip)hand.tracking.position_meters[0]+=.4f;
		assert(centered.update(input,true,out,553) && near(out[1],11.309932f));
		// A hand losing tracking rebinds on the current aim without a jump.
		input.focused=true;input.grip[0].valid=false;
		assert(centered.update(input,true,out,553) && near(out[1],11.309932f));
		assert(centered.update(input,true,out,553) && near(out[1],11.309932f));
		// A different gun takes the off-handle hands as aim (absolute again).
		input.grip[0].valid=true;
		for(unsigned h=0;h<2;++h)input.grip[h].tracking.position_meters={side+(h?.2f:-.2f)+.1f,-.2f,-.6f};
		tracking.local_position_units={.2f*39.37f,-side*39.37f,.1f*39.37f};
		assert(centered.update(input,true,out,962) && near(out[1],11.309932f));
		assert(centered.take_entry() && !centered.take_entry());
		// Recenter rebinds without a jump and without a new entry.
		++spatial.generation;input.reference_generation=spatial.generation;
		assert(centered.update(input,true,out,962));
		assert(!centered.take_entry());
		assert(!centered.update(input,false,out,962));
		assert(centered.update(input,true,out,962) && centered.take_entry()); // Remount.
	}
	std::cout<<"MOUNTED_HAND_AIM_OK\n";
}
