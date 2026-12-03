#pragma once
#include "pose_filter.hpp"

namespace vr::mounted_camera_transport
{
	inline pose_filter::pose translation_frame(pose_filter::pose carrier) noexcept
	{
		// A ground turret's aim may rotate its root too. Carry the seat with its
		// base translation, never with the barrel or native orbiting player body.
		carrier.orientation=pose_filter::identity;return carrier;
	}
	// Centre of a mounted gun's arcs (native pitch down-positive, yaw), from the
	// player's view clamp: H1 playerState viewAngleClampBase +0x12C and
	// viewAngleClampRange +0x134 (pitch, yaw). Heat minigun: base 352.5/241, range
	// 37.5/75 (= turretInfo arcs); airlift Mk19: base yaw follows the carrier.
	// The seat faces the yaw centre level, inside the pitch arc.
	inline bool seat_centre(std::array<float,2> base,std::array<float,2> range,std::array<float,2>& centre) noexcept
	{
		for(unsigned i=0;i<2;++i)
			if(!std::isfinite(base[i]) || !std::isfinite(range[i]) || std::abs(base[i])>720.f || range[i]<0.f)return false;
		if(!(range[1]>0.f))return false; // No clamp: not a mounted gun view.
		const float pitch=std::remainder(base[0],360.f);
		centre={range[0]>0.f && range[0]<90.f ? std::clamp(0.f,pitch-range[0],pitch+range[0]):0.f,std::remainder(base[1],360.f)};
		return true;
	}
	inline float heading(const pose_filter::matrix& axis) noexcept
	{return std::atan2(axis[0][1],axis[0][0])*57.29577951308232f;}
	// Turn a carrier frame about its own up axis (rows forward, left, up).
	inline pose_filter::matrix turned(pose_filter::matrix axis,float degrees) noexcept
	{
		const float r=degrees/57.29577951308232f,c=std::cos(r),s=std::sin(r);
		const auto f=axis[0],l=axis[1];
		for(unsigned i=0;i<3;++i){axis[0][i]=c*f[i]+s*l[i];axis[1][i]=c*l[i]-s*f[i];}
		return axis;
	}
	// Freeze the seat in its carrier, never in the world or the aiming gun.
	class seat_anchor
	{
		bool valid_{};
		std::uint64_t owner_{},revision_{};
		std::uintptr_t object_{};
		int time_{};
		pose_filter::vec local_{};
	public:
		void reset() noexcept {valid_=false;}
		std::uint64_t revision() const noexcept {return revision_;}
		bool update(std::uint64_t owner,std::uintptr_t object,int time,const pose_filter::pose& carrier,
			pose_filter::vec native_eye,pose_filter::vec& eye) noexcept
		{
			if(!pose_filter::valid(carrier) || !pose_filter::valid({native_eye}))
			{reset();return false;}
			if(!valid_ || owner!=owner_ || object!=object_ || time<time_)
			{
				// Only acquisition needs a nearby native eye. Linked/native view
				// origins may stay at the entry point while their carrier moves.
				if(pose_filter::length(pose_filter::sub(native_eye,carrier.position))>512.f)
				{reset();return false;}
				local_=pose_filter::compose(pose_filter::inverse(carrier),{native_eye}).position;
				valid_=true;owner_=owner;object_=object;++revision_;
			}
			time_=time;eye=pose_filter::compose(carrier,{local_}).position;return true;
		}
	};
}
