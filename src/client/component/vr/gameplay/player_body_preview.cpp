#include <std_include.hpp>
#include "player_body_models.hpp"
#include "controller_stance.hpp"
#include "empty_hands_native.hpp"
#include "native_scripted_control.hpp"
#include "vehicles/runtime.hpp"
#include "../head_pose_bridge.hpp"
#include "../spatial_math.hpp"
#include "component/command.hpp"
#include "component/console.hpp"
#include "component/fastfiles.hpp"
#include "component/scene_models.hpp"
#include "component/scene_skeletal_model.hpp"
#include "component/scheduler.hpp"
#include "game/dvars.hpp"
#include "loader/component_loader.hpp"
#include <utils/flags.hpp>

namespace vr::gameplay::player_body
{
	namespace
	{
		using spatial_math::quat;
		using spatial_math::vec;

		struct body_rig
		{
			scene_models::skeletal_model skeleton;
			std::vector<game::DObjAnimMat> bind_pose;
			vec floor_origin{};
			std::array<std::uint32_t, 8> hidden{};

			bool bind(game::XModel* model)
			{
				if (!model || model->numRootBones != 1 || model->numBones < 3 || model->numBones > 254 ||
					!model->baseMat || !model->boneNames || !model->parentList || !model->numsurfs || model->numCompositeModels)
					return false;

				int left_ankle = -1, right_ankle = -1, spine = -1, view = -1;
				std::array<bool, 255> hide{};
				for (int i = 0; i < model->numBones; ++i)
				{
					const char* label = game::SL_ConvertToString(model->boneNames[i]);
					if (!label) return false;
					const std::string_view name(label);
					if (name == "tag_view") view = i;
					if (name == "j_ankle_le") left_ankle = i;
					if (name == "j_ankle_ri") right_ankle = i;
					if (name == "j_spineupper" || name == "j_spine4") spine = i;
					if (i)
					{
						const int distance = model->parentList[i - 1];
						if (distance <= 0 || distance > i) return false;
						hide[i] = hide[i - distance];
					}
					hide[i] = hide[i] || name == "j_neck" || name == "j_head" ||
						name == "j_shoulder_le" || name == "j_shoulder_ri";
					if (hide[i]) hidden[i / 32] |= 0x80000000u >> (i % 32);
				}
				if (left_ankle < 0 || right_ankle < 0 || spine < 0) return false;
				bind_pose.assign(model->baseMat, model->baseMat + model->numBones);
				const auto* chest = bind_pose[spine].trans;
				const float ankles = std::min(bind_pose[left_ankle].trans[2], bind_pose[right_ankle].trans[2]);
				// XModel bounds include the sole. Some cinematic models have bounds enlarged for animation.
				const float bottom = model->bounds.midPoint[2] - model->bounds.halfSize[2];
				const auto* eye = view >= 0 ? bind_pose[view].trans : chest;
				floor_origin = {eye[0] + (view >= 0 ? 0.f : 3.f), eye[1],
					bottom <= ankles && ankles - bottom < 8.f ? bottom : ankles - 3.f};
				return chest[2] > floor_origin[2] + 12.f;
			}
		};

		const game::dvar_t* enabled{};
		const game::dvar_t* setback{};
		std::atomic_bool alive{true};
		std::mutex state_mutex;
		std::unique_ptr<body_rig> body;
		game::XModel* bound_hands{};
		std::string hand_name, selected_model;
		std::chrono::steady_clock::time_point retry_after;
		const char* reason = "waiting for character";
		std::uint64_t submitted{}, rejected{};

		void retire()
		{
			const std::lock_guard lock(state_mutex);
			body.reset();
			bound_hands = nullptr;
			hand_name.clear();
			selected_model.clear();
			reason = "waiting for character";
		}

		void prepare()
		{
			if (!alive || !enabled || !enabled->current.enabled) return;
			auto* hand_model = hands::empty_native::current_character_hands();
			const auto now = std::chrono::steady_clock::now();
			bool drain;
			{
				const std::lock_guard lock(state_mutex);
				if (hand_model == bound_hands && (body || !hand_model || selected_model.empty() || now < retry_after)) return;
				drain = body != nullptr;
			}
			// The old DObj may still be referenced by the previous frame. Never hold our mutex across the drain.
			if (drain) game::R_SyncRenderThread();
			const std::lock_guard lock(state_mutex);
			body.reset();
			bound_hands = hand_model;
			retry_after = now + 1s;
			hand_name = hand_model ? hand_model->name : "";
			selected_model = model_for_hands(hand_name);
			if (selected_model.empty()) { reason = "no matching body for active hands"; return; }
			auto* model = game::DB_FindXAssetHeader(game::ASSET_TYPE_XMODEL, selected_model.c_str(), 0).model;
			if (!model || !model->name || selected_model != model->name) { reason = "body asset unavailable"; return; }
			auto rig = std::make_unique<body_rig>();
			if (!rig->bind(model)) { reason = "body rig unsupported"; return; }
			if (!rig->skeleton.create(model, nullptr, nullptr, rig->hidden)) { reason = "skeletal scene unavailable"; return; }
			body = std::move(rig);
			reason = "ready";
		}

		void draw()
		{
			if (!alive || !enabled || !enabled->current.enabled || !game::CL_IsCgameInitialized()) return;
			const auto* ps = game::CG_GetPredictedPlayerState(0);
			const std::lock_guard lock(state_mutex);
			if (!body || !ps) return;
			if (!scripted_control::hands_allowed(ps) || scripted_motion::linked_parent() >= 0 || vehicles::active())
			{
				reason = "native camera or character owns body";
				return;
			}
			// This preview uses a standing bind pose. Defer to native scenes during low stances.
			if (controller_input::native_posture(ps->pm_flags) != controller_input::posture::stand ||
				!std::isfinite(ps->viewHeightCurrent) || ps->viewHeightCurrent < 50.f)
			{
				reason = "outside standing stance";
				return;
			}
			vec origin{ps->origin[0], ps->origin[1], ps->origin[2]};
			float yaw = ps->viewangles[1] * 0.01745329252f;
			head_pose_bridge::spatial_frame frame;
			if (head_pose_bridge::get_spatial_frame(frame) && frame.body.valid &&
				std::chrono::steady_clock::now() - frame.captured_at < 150ms)
			{
				origin[0] = frame.body.position[0];
				origin[1] = frame.body.position[1];
				yaw = std::atan2(frame.body.yaw_axis[0][1], frame.body.yaw_axis[0][0]);
			}
			// The cinematic bind pose places the eye over the open waist. Move the standing
			// mesh behind the eye so looking down sees its front and the tops of the boots.
			auto model_anchor = body->floor_origin;
			model_anchor[0] += setback->current.value;
			// Only yaw rotates the body. The authored eye offset and boot height stay in model space.
			const quat facing{0, 0, std::sin(yaw * .5f), std::cos(yaw * .5f)};
			std::array<game::DObjAnimMat, 255> placed{};
			for (size_t i = 0; i < body->bind_pose.size(); ++i)
			{
				const auto& b = body->bind_pose[i];
				const vec position{b.trans[0], b.trans[1], b.trans[2]};
				const auto offset = spatial_math::sub(position, model_anchor);
				const auto world = spatial_math::add(origin, spatial_math::rotate(facing, offset));
				const auto rotation = spatial_math::multiply(facing, {b.quat[0], b.quat[1], b.quat[2], b.quat[3]});
				std::copy(world.begin(), world.end(), placed[i].trans);
				std::copy(rotation.begin(), rotation.end(), placed[i].quat);
				placed[i].transWeight = 2.f;
			}
			if (body->skeleton.submit(std::span{placed}.first(body->bind_pose.size()), scene_models::no_cast_shadow))
			{
				++submitted;
				reason = "standing body submitted";
			}
			else
			{
				++rejected;
				reason = "native pose rejected";
			}
		}
	}

	class component final : public component_interface
	{
	public:
		void post_unpack() override
		{
			enabled = dvars::register_bool("vr_body_preview", utils::flags::has_flag("body-preview"),
				game::DVAR_FLAG_NONE, "Preview the standing player body in ordinary first-person gameplay");
			setback = dvars::register_float("vr_body_preview_setback", 9.f, 0.f, 20.f,
				game::DVAR_FLAG_NONE, "Distance in game units to place the standing body behind the eye");
			command::add("vr_body_preview_status", []
			{
				const std::lock_guard lock(state_mutex);
				console::info("[VR body] enabled=%d hands=%s model=%s bones=%zu submitted=%llu rejected=%llu state=%s\n",
					enabled->current.enabled, hand_name.c_str(), selected_model.c_str(), body ? body->bind_pose.size() : 0,
					submitted, rejected, enabled->current.enabled ? reason : "disabled");
			});
			fastfiles::on_pre_unload(retire);
			scheduler::loop(prepare, scheduler::pipeline::main, 200ms);
			scene_models::on_submit(draw);
		}

		void pre_destroy() override
		{
			alive = false;
			retire();
		}
	};
}

REGISTER_COMPONENT(vr::gameplay::player_body::component)
