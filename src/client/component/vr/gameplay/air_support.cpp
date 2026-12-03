#include <std_include.hpp>
#include "air_support.hpp"
#include "native_action_slots.hpp"
#include "weapon_carry_runtime.hpp"
#include "native_ammunition.hpp"
#include "chest_equipment.hpp"
#include "native_carry.hpp"
#include "../head_pose_bridge.hpp"
#include "../digital_button_gate.hpp"
#include "component/command.hpp"
#include "component/console.hpp"
#include "component/scheduler.hpp"
#include "component/scripting.hpp"
#include "component/scene_models.hpp"
#include "component/scene_model_record.hpp"
#include "component/scene_rigid_part.hpp"
#include "component/fastfiles.hpp"
#include "game/scripting/execution.hpp"
#include "game/game.hpp"
#include "loader/component_loader.hpp"
#include <utils/native_memory.hpp>
#include <bitset>

namespace vr::gameplay::air_support
{
	namespace
	{
		using vec = head_pose_bridge::vector3;
		// Both use maps/air_support_shared (arrow from geteye/getplayerangles,
		// call on weapon_fired): village_assault Cobra, and village_defend (Heat)
		// "airstrike_support" in action slot 2 (GitHub #10: Heat strikes never
		// selected because only the Cobra name was recognised).
		bool device(std::string_view name) noexcept
		{return name == "cobra_air_support" || name == "airstrike_support";}
		std::atomic<int> pointer{-1};
		int gesture_hand{-1};
		std::array<controller_input::digital_press_gate, 2> grips{};
		std::string previous_weapon;
		// The VR carry stows the held gun when the designator is selected. Draw it
		// back into the same hand once the designator is put away or fired.
		struct remembered {weapons::carry::identity id{};vr::hand hand{vr::hand::none};};
		remembered restore{};
		bool was_active{};
		std::chrono::steady_clock::time_point ended{};
		std::atomic_uint64_t restores{};
		std::atomic_uint64_t selections{}, cancels{}, views{};
		std::atomic<const char*> reason{"waiting"};
		bool running{true};
		const char* weapon_name(std::uint32_t token) noexcept
		{
			const auto index = token & 0x1ff;
			if (!index) return nullptr;
			const auto* definition = game::weapon_defs[index];
			const char* name{};
			return definition && utils::native_memory::read_bytes(&name, &definition->szInternalName, sizeof(name)) ? name : nullptr;
		}
		std::uint32_t current_weapon() noexcept
		{
			std::uint32_t token{};
			utils::native_memory::read_bytes(&token, reinterpret_cast<const std::byte*>(&game::g_entities[0]) + 0x80, sizeof(token));
			return token & 0x1ff;
		}
		struct slot {int index{-1};std::uint32_t weapon{};};
		// MWR action slots: types ps+0x1DE0, weapons ps+0x1DF0 (native_action_slots).
		slot designator_slot() noexcept
		{
			const auto* ps = reinterpret_cast<const std::byte*>(game::g_entities[0].client);
			if (!ps) return {};
			for (int i = 0; i < 4; ++i)
			{
				std::uint32_t type{}, weapon{};
				if (!utils::native_memory::read_bytes(&type, ps + 0x1de0 + i * 4, 4) ||
					!utils::native_memory::read_bytes(&weapon, ps + 0x1df0 + i * 4, 4)) return {};
				const auto* name = type == 1 ? weapon_name(weapon) : nullptr;
				if (name && device(name)) return {i, weapon};
			}
			return {};
		}
		bool selected() noexcept
		{
			const auto* name = weapon_name(current_weapon());
			return name && device(name);
		}
		// The hand at the side of the head, ear height, as a radio handset.
		bool at_ear(const head_pose_bridge::spatial_frame& frame, const controller_input::frame& input, int h) noexcept
		{
			head_pose_bridge::world_pose hand;
			if (!input.grip[h].valid || !head_pose_bridge::tracking_to_world(frame, input.grip[h].tracking, hand)) return false;
			vec d{};
			for (int i = 0; i < 3; ++i) d[i] = (hand.position[i] - frame.head_position[i]) / frame.units_per_meter;
			float lateral{}, forward{};
			for (int i = 0; i < 3; ++i) {forward += d[i] * frame.head_yaw_axis[0][i];lateral += d[i] * frame.head_yaw_axis[1][i];}
			const float side = h == 0 ? lateral : -lateral; // Left hand on the left side.
			// Widened (players found the radio hard to hit, 2026-11-19): 4-32 cm out, was 5-25 cm,
			// and +-22 cm forward/vertical, was +-15 cm.
			return side >= .04f && side <= .32f && std::abs(forward) <= .22f && std::abs(d[2]) <= .22f;
		}
		void tick()
		{
			if (!running || !game::CL_IsCgameInitialized() || !game::g_entities[0].client) {pointer = -1;return;}
			const auto s = designator_slot();
			const bool active = selected();
			if (!s.weapon && !active) {pointer = -1;gesture_hand = -1;reason = "no air support slot";return;}
			const auto input = controller_input::latest_interaction();
			head_pose_bridge::spatial_frame frame;
			const bool tracked = input.focused && head_pose_bridge::get_spatial_frame(frame) && frame.generation == input.reference_generation;
			for (int h = 0; h < 2; ++h)
			{
				if (!grips[h].consume(input.squeeze[h]) || !tracked || !at_ear(frame, input, h)) continue;
				if (!active && s.weapon)
				{
					const auto* name = weapon_name(current_weapon());
					previous_weapon = name ? name : "";
					gesture_hand = h;
					restore = {};
					for (const auto& held : weapons::carry::held_instances())
						if (held.id && vr::valid_hand(held.owner.rear)) restore = {held.id, held.owner.rear};
					equipment::action_slots::request(unsigned(s.index), 1, s.weapon);
					++selections;reason = "designator requested";
				}
				else if (active)
				{
					try
					{
						const scripting::entity player{game::scr_entref_t{0, 0}};
						if (!previous_weapon.empty()) player.call("switchtoweapon", {previous_weapon});
						++cancels;reason = "designator put away";
					}
					catch (...) {reason = "put away rejected";}
				}
			}
			if (was_active && !active) ended = std::chrono::steady_clock::now();
			was_active = active;
			if (!active && restore.id && vr::valid_hand(restore.hand))
			{
				if (std::chrono::steady_clock::now() - ended > 3s) restore = {};
				else if (weapons::carry::hand_has_weapon(restore.hand)) restore = {}; // Already back in hand.
				else
				{
					for (const auto& item : weapons::carry::visible_instances(false))
						if (item.id == restore.id && weapons::carry::ordinary_slot(item.at))
						{
							if (weapons::carry::debug_draw(item.at, restore.hand)) {++restores;restore = {};}
							break;
						}
				}
			}
			if (active && gesture_hand < 0) gesture_hand = 0; // Selected natively (keyboard).
			pointer = active ? gesture_hand : -1;
			if (active) reason = "designating";
		}

		// Claymore (sniperescape action slot 4): Grip on the claymore shown on the torso
		// (below the grenades) takes it: the native claymore is selected. Letting go of
		// Grip plants it (user 2026-11-19, was: lower the hand to the floor): on the ground
		// within 40 cm below the hand, otherwise where that hand points (3 m). The native
		// plant fires once and the claymore is moved to that spot, facing away from the
		// player; then the previous gun returns. Letting go at the torso slot, or with no
		// ground target, puts it away. (Floor Grip alone never plants: Price pickup.)
		constexpr std::string_view claymore = "claymore";
		enum class plant_phase {idle, holstering, selecting, held, firing, returning};
		slot plant_slot{};
		int plant_retries{};
		int plant_hand{-1};
		plant_phase plant{};
		std::chrono::steady_clock::time_point plant_at{};
		std::string plant_previous;
		remembered plant_restore{};
		std::array<controller_input::digital_press_gate, 2> floor_grips{};
		std::atomic_bool plant_attack{};
		std::atomic_uint64_t plants{},relocations{};
		// Last torso Grip that did not take the claymore; last relocation outcome.
		std::atomic<const char*> claymore_skip{"none"},relocation_result{"none"};
		// Plant target, sampled while held and frozen when Grip is let go.
		struct plant_target {bool valid{};vec ground{};float yaw{};};
		plant_target target{},planting{};
		bool plant_requested{};
		// MWR claymores are native (no script arms them): eType 3 missiles with
		// the claymore weapon (+0x80), in use at +0xBC. Snapshot before the plant;
		// the one that appears afterwards is the player's new claymore.
		std::bitset<2048> before_plant{};
		int settling{-1};vec settled_at{};int still_ticks{}; // New claymore until it rests.
		bool live_claymore(int n,std::uint32_t weapon) noexcept
		{
			const auto* e=reinterpret_cast<const std::byte*>(&game::g_entities[n]);
			std::uint8_t type{},used{};std::uint32_t token{};
			return utils::native_memory::read_bytes(&type,e,1) && utils::native_memory::read_bytes(&used,e+0xbc,1) &&
				utils::native_memory::read_bytes(&token,e+0x80,4) && type==3 && used && (token&0x1ff)==weapon;
		}
		bool walkable_hit(const vec& from,const vec& to,vec& hit)
		{
			game::trace_t t{};game::Bounds point{};
			game::G_TraceCapsule(&t,from.data(),to.data(),&point,0,0x280e831);
			if(!std::isfinite(t.fraction) || t.fraction<0 || t.fraction>=1 || t.startsolid || t.allsolid || !(t.normal[2]>=.7071067f))return false;
			for(int i=0;i<3;++i)hit[i]=from[i]+(to[i]-from[i])*t.fraction;
			return true;
		}
		plant_target sample_target(const head_pose_bridge::spatial_frame& frame,const controller_input::frame& input,int h)
		{
			head_pose_bridge::world_pose hand,aim;
			if(h<0 || !input.grip[h].valid || !head_pose_bridge::tracking_to_world(frame,input.grip[h].tracking,hand))return {};
			const float u=frame.units_per_meter;plant_target out;
			// Set down: ground straight below the hand.
			if(walkable_hit(hand.position,{hand.position[0],hand.position[1],hand.position[2]-.4f*u},out.ground))out.valid=true;
			// Pointed: along the hand's aim, visible from the head.
			else if(input.aim[h].valid && head_pose_bridge::tracking_to_world(frame,input.aim[h].tracking,aim))
			{
				vec end{};for(int i=0;i<3;++i)end[i]=aim.position[i]+aim.axis[0][i]*3.f*u;
				if(walkable_hit(aim.position,end,out.ground))
				{
					game::trace_t visible{};game::Bounds point{};vec eye=frame.head_position;
					game::G_TraceCapsule(&visible,eye.data(),out.ground.data(),&point,0,0x280e831);
					out.valid=!visible.startsolid && !visible.allsolid && visible.fraction>=.97f;
				}
			}
			// Face away from the player.
			const float dx=out.ground[0]-frame.head_position[0],dy=out.ground[1]-frame.head_position[1];
			out.yaw=std::hypot(dx,dy)>1.f?std::atan2(dy,dx)*57.29577951308232f:
				std::atan2(frame.head_yaw_axis[0][1],frame.head_yaw_axis[0][0])*57.29577951308232f;
			return out;
		}
		// Returns true while a planted claymore still has to be moved.
		bool relocate(std::uint32_t weapon)
		{
			// The native plant drops the claymore at the feet. Once it rests (a
			// moving missile keeps its trajectory and would fall through the new
			// spot), move it to the chosen spot; its native detection cone follows.
			if(!planting.valid)return false;
			if(settling<0)
				for(int n=1;n<2048;++n)if(!before_plant.test(n) && live_claymore(n,weapon)){settling=n;still_ticks=0;settled_at={NAN,0,0};break;}
			if(settling<0)return true;
			if(!live_claymore(settling,weapon)){relocation_result="planted claymore vanished";planting={};settling=-1;return false;}
			vec at{};std::memcpy(at.data(),reinterpret_cast<const std::byte*>(&game::g_entities[settling])+0xf4,sizeof(at));
			still_ticks=at==settled_at?still_ticks+1:0;settled_at=at;
			if(still_ticks<3)return true;
			try
			{
				const scripting::entity mine{game::scr_entref_t{static_cast<unsigned short>(settling),0}};
				mine.set("origin",scripting::vector{planting.ground[0],planting.ground[1],planting.ground[2]});
				mine.set("angles",scripting::vector{0.f,planting.yaw,0.f});
				++relocations;relocation_result="placed at target";
			}
			catch(...){relocation_result="relocation rejected";}
			planting={};settling=-1;return false;
		}
		// Yellow placement silhouette (user 2026-11-19): the claymore drawn with the
		// native objective material at the target while it is held. Same donor and
		// preview mesh as special_equipment_runtime (H2 abdominal path, unported).
		struct preview_assets {std::uint32_t weapon{};game::XModel* source{};game::XModel lod0{};std::unique_ptr<scene_models::rigid_part> part;};
		struct preview_state {bool valid{};vec ground{};float yaw{};std::chrono::steady_clock::time_point at{};};
		std::mutex preview_mutex;
		std::shared_ptr<preview_assets> preview_built;       // Main owner.
		std::vector<std::shared_ptr<preview_assets>> preview_cache;
		std::shared_ptr<preview_assets> preview_ready;       // Guarded by preview_mutex.
		preview_state preview_target;                        // Guarded by preview_mutex.
		std::atomic<std::uint32_t> preview_weapon{};
		std::atomic<const char*> preview_reason{"waiting"};
		std::atomic_uint64_t preview_frames{};
		unsigned short preview_lighting{};
		bool preview_fresh(const preview_state& p) noexcept
		{const auto now=std::chrono::steady_clock::now();return p.valid && now>=p.at && now-p.at<=150ms;}
		void publish_preview(bool valid,const plant_target& t)
		{const std::lock_guard lock(preview_mutex);preview_target={valid && t.valid,t.ground,t.yaw,std::chrono::steady_clock::now()};}
		void build_preview()
		{
			const auto weapon=preview_weapon.load();
			if(!weapon || weapon>=512 || !scene_models::ready() || (preview_built && preview_built->weapon==weapon))return;
			const auto* definition=game::weapon_defs[weapon];if(!definition)return;
			auto* model=definition->projectileModel?definition->projectileModel:definition->worldModel?definition->worldModel[0]:nullptr;
			if(!model || !model->numBones || !model->numLods || !model->numsurfs || model->numCompositeModels)return;
			for(const auto& previous:preview_cache)
				if(previous->weapon==weapon && previous->source==model)
				{preview_built=previous;const std::lock_guard lock(preview_mutex);preview_ready=previous;return;}
			if(preview_cache.size()>=4){preview_reason="preview cache full";return;}
			game::Material* objective{};
			fastfiles::enum_assets(game::ASSET_TYPE_MATERIAL,[&](game::XAssetHeader header){
				auto* m=header.material;if(objective || !m || !m->techniqueSet || !m->techniqueSet->name)return;
				if(std::string_view(m->techniqueSet->name)!="m_unlit_add_lin_ndw_cltrans_objective" || !m->constantTable || m->constantCount>64)return;
				for(unsigned i=0;i<m->constantCount;++i){const auto& c=m->constantTable[i];
					if(std::string_view(c.name,strnlen(c.name,sizeof(c.name)))=="colorObjMax" && c.literal[0]>.8f && c.literal[1]>.6f && c.literal[2]<.2f)objective=m;}
			},false);
			if(!objective){preview_reason="objective material not loaded";return;}
			auto next=std::make_shared<preview_assets>();next->weapon=weapon;next->source=model;
			// Private LOD0 descriptor: the source asset keeps all native LODs.
			next->lod0=*model;next->lod0.numLods=1;next->lod0.numsurfs=static_cast<unsigned char>(model->lodInfo[0].numsurfs);
			next->lod0.materialHandles=model->materialHandles+model->lodInfo[0].surfIndex;next->lod0.lodInfo[0].surfIndex=0;
			std::array<unsigned,32> groups{};unsigned count{};
			for(unsigned n=0;n<next->lod0.numsurfs;++n){const auto& surface=next->lod0.lodInfo[0].surfs[n];
				if(surface.rigidVertListCount>32 || !surface.rigidVertLists){preview_reason="preview surfaces rejected";return;}
				for(unsigned b=0;b<surface.rigidVertListCount;++b){const unsigned bone=surface.rigidVertLists[b].boneOffset/64;
					if(std::find(groups.begin(),groups.begin()+count,bone)==groups.begin()+count){if(count==groups.size())return;groups[count++]=bone;}}}
			next->part=std::make_unique<scene_models::rigid_part>();
			if(!count || !next->part->create(&next->lod0,groups[0],{groups.data(),count}) || !next->part->preview_material(objective))
			{preview_reason="preview mesh rejected";return;}
			const std::array<scene_models::runtime_model,1> identities{{{next->part->model(),model}}};
			if(!scene_models::register_runtime_models(identities)){preview_reason="preview registration rejected";return;}
			preview_cache.push_back(next);preview_built=next;preview_reason="preview ready";
			const std::lock_guard lock(preview_mutex);preview_ready=next;
		}
		void submit_preview()
		{
			std::shared_ptr<preview_assets> assets;preview_state p;
			{const std::lock_guard lock(preview_mutex);assets=preview_ready;p=preview_target;}
			if(!assets || !assets->part || !preview_fresh(p) || assets->weapon!=preview_weapon.load())return;
			game::GfxScaledPlacement placement{};placement.scale=1;
			std::copy(p.ground.begin(),p.ground.end(),placement.base.origin);
			const float half=p.yaw*.5f/57.29577951308232f;
			placement.base.quat[0]=0;placement.base.quat[1]=0;placement.base.quat[2]=std::sin(half);placement.base.quat[3]=std::cos(half);
			float white[4]{1,1,1,1};
			scene_models::submit(assets->part->model(),&placement,scene_models::no_cast_shadow,&preview_lighting,white,white,white,8.f);
			++preview_frames;
		}
		scene_models::placement_result prepare_preview(const scene_models::preparation&,const void* entry,game::GfxPlacement&,game::GfxPlacement&) noexcept
		{
			std::uintptr_t handle{};
			if(!scene_models::native_entry::lighting(entry,handle) || handle!=reinterpret_cast<std::uintptr_t>(&preview_lighting))
				return scene_models::placement_result::unchanged;
			preview_state p;{const std::lock_guard lock(preview_mutex);p=preview_target;}
			return preview_fresh(p)?scene_models::placement_result::retain:scene_models::placement_result::omit;
		}
		void retire_preview()
		{
			preview_weapon=0;preview_built.reset();preview_cache.clear();
			const std::lock_guard lock(preview_mutex);preview_ready.reset();preview_target={};
		}
		slot claymore_slot() noexcept
		{
			const auto* ps = reinterpret_cast<const std::byte*>(game::g_entities[0].client);
			if (!ps) return {};
			for (int i = 0; i < 4; ++i)
			{
				std::uint32_t type{}, weapon{};
				if (!utils::native_memory::read_bytes(&type, ps + 0x1de0 + i * 4, 4) ||
					!utils::native_memory::read_bytes(&weapon, ps + 0x1df0 + i * 4, 4)) return {};
				const auto* name = type == 1 ? weapon_name(weapon) : nullptr;
				if (name && std::string_view(name) == claymore) return {i, weapon};
			}
			return {};
		}
		bool at_torso_slot(const head_pose_bridge::spatial_frame& frame, const controller_input::frame& input, int h) noexcept
		{
			// The claymore shown on the torso below the grenades (chest_equipment).
			head_pose_bridge::world_pose hand;
			if (!input.grip[h].valid || !head_pose_bridge::tracking_to_world(frame, input.grip[h].tracking, hand)) return false;
			return equipment::claymore_grab_distance(frame, equipment::locate_chest(frame), hand.position) <= 1;
		}
		void put_away() noexcept
		{
			// Taken with empty hands: back to no weapon (the carry's empty-hand selection),
			// or the claymore stays selected and cannot be taken again.
			if (plant_previous.empty() || plant_previous == claymore) {(void)weapons::native_carry::select(0);return;}
			try
			{
				const scripting::entity player{game::scr_entref_t{0, 0}};
				player.call("switchtoweapon", {plant_previous});
			}
			catch (...) {}
		}
		void tick_claymore()
		{
			const auto s = claymore_slot();
			const auto* name = weapon_name(current_weapon());
			const bool active = name && std::string_view(name) == claymore;
			const auto now = std::chrono::steady_clock::now();
			const auto input = controller_input::latest_interaction();
			head_pose_bridge::spatial_frame frame;
			const bool tracked = input.focused && head_pose_bridge::get_spatial_frame(frame) && frame.generation == input.reference_generation;
			for (int h = 0; h < 2; ++h)
			{
				if (!floor_grips[h].consume(input.squeeze[h])) continue;
				const char* skip = !tracked ? "untracked" : plant != plant_phase::idle ? "busy" : !s.weapon ? "no slot" : active ? "already selected" :
					weapons::carry::hand_has_weapon(vr::hand(h)) ? "hand holds a gun" : !at_torso_slot(frame, input, h) ? "not at torso slot" : nullptr;
				if (skip) {claymore_skip = skip;continue;}
				plant_hand = h;target={};planting={};plant_requested=false;
				plant_previous = name ? name : "";
				plant_restore = {};
				for (const auto& held : weapons::carry::held_instances())
					if (held.id && vr::valid_hand(held.owner.rear)) plant_restore = {held.id, held.owner.rear};
				// The carry re-selects a held gun within a second (mock: usp back before
				// the plant; with empty hands it planted). Holster the held gun first and
				// draw it back into the same hand afterwards (returning phase).
				bool holstered{};
				if (plant_restore.id)
					for (const auto slot_at : {weapons::carry::location::right_waist, weapons::carry::location::left_waist, weapons::carry::location::back})
						if (weapons::carry::debug_release(slot_at, false)) {holstered = true;break;}
				// Select once the holster's own native selection (none) has settled.
				plant_slot = s;plant_at = now;plant_retries = 0;
				if (holstered) {plant = plant_phase::holstering;reason = "claymore: holstering";}
				else {equipment::action_slots::request(unsigned(s.index), 1, s.weapon);plant = plant_phase::selecting;reason = "claymore requested";}
			}
			const bool holding = plant_hand >= 0 && input.squeeze[plant_hand].active && input.squeeze[plant_hand].down;
			const bool carrying = plant == plant_phase::holstering || plant == plant_phase::selecting || plant == plant_phase::held;
			if (holding && carrying && tracked) target = sample_target(frame, input, plant_hand);
			preview_weapon = s.weapon;
			publish_preview(holding && carrying && tracked, target);
			// Grip let go: plant at the target, or put the claymore away (torso slot / no ground).
			if (!holding && carrying && !plant_requested)
			{
				if (target.valid && !(tracked && at_torso_slot(frame, input, plant_hand))) {plant_requested = true;planting = target;reason = "claymore: plant requested";}
				else
				{
					if (active) put_away();
					plant = plant_phase::returning;plant_at = now;reason = "claymore put away";
				}
			}
			switch (plant)
			{
			case plant_phase::holstering:
				if (now - plant_at > 400ms)
				{
					equipment::action_slots::request(unsigned(plant_slot.index), 1, plant_slot.weapon);
					plant = plant_phase::selecting;plant_at = now;reason = "claymore requested";
				}
				break;
			case plant_phase::selecting:
				// The raise animation runs before the native fire accepts the attack.
				if (active && now - plant_at > 700ms) {plant = plant_phase::held;plant_at = now;reason = "claymore in hand";}
				else if (!active && now - plant_at > 800ms && plant_retries < 3)
				{
					// A switch still settling (holster) can swallow the slot press: press again.
					equipment::action_slots::request(unsigned(plant_slot.index), 1, plant_slot.weapon);
					++plant_retries;plant_at = now;
				}
				else if (!active && now - plant_at > 800ms) {plant = plant_phase::returning;plant_at = now;}
				break;
			case plant_phase::held:
				// Raised; planted once Grip is let go at a target.
				if (!active) {plant = plant_phase::returning;plant_at = now;}
				else if (plant_requested)
				{
					settling=-1;before_plant.reset();for(int n=1;n<2048;++n)if(live_claymore(n,plant_slot.weapon))before_plant.set(n);
					plant = plant_phase::firing;plant_at = now;plant_attack = true;plant_requested = false;
				}
				break;
			case plant_phase::firing:
				(void)relocate(plant_slot.weapon);
				// Hold, then release: the claymore is planted by the release animation.
				if (plant_attack && now - plant_at > 400ms) {plant_attack = false;plant_at = now;}
				else if (!plant_attack && (!active || now - plant_at > 1500ms))
				{
					++plants;plant = plant_phase::returning;plant_at = now;reason = "claymore planted";
					if (active) put_away();
				}
				break;
			case plant_phase::returning:
				// Keep moving a claymore that is still settling (up to 2 s).
				if (relocate(plant_slot.weapon) && now - plant_at < 2s) break;
				planting = {};settling = -1;
				if (plant_restore.id && !active && !weapons::carry::hand_has_weapon(plant_restore.hand))
					for (const auto& item : weapons::carry::visible_instances(false))
						if (item.id == plant_restore.id && weapons::carry::ordinary_slot(item.at))
						{
							if (weapons::carry::debug_draw(item.at, plant_restore.hand)) {++restores;plant_restore = {};}
							break;
						}
				if (!plant_restore.id || now - plant_at > 3s) {plant = plant_phase::idle;plant_restore = {};plant_hand = -1;}
				break;
			default:
				break;
			}
		}
	}
	int pointing_hand() noexcept {return pointer.load();}
	bool plant_attack_requested() noexcept {return plant_attack.load();}
	bool apply_view(const controller_input::frame& input, float* angles, const float* delta_angles) noexcept
	{
		const int h = pointer.load();
		head_pose_bridge::spatial_frame frame;
		if (h < 0 || !input.focused || !input.aim[h].valid || !head_pose_bridge::get_spatial_frame(frame) ||
			frame.generation != input.reference_generation) return false;
		// Pointing direction (OpenXR -Z) in the HMD tracking reference, H2 axes.
		const auto& r = frame.reference.orientation;const auto& o = input.aim[h].tracking.orientation;
		vec t{}, local{};
		for (int i = 0; i < 3; ++i) t[i] = -o[i][2];
		for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) local[i] += r[j][i] * t[j];
		const vec forward{-local[2], -local[0], local[1]};
		const float horizontal = std::hypot(forward[0], forward[1]);
		if (!(horizontal > .05f)) return false;
		const float pitch = std::atan2(forward[2], horizontal) * 57.29577951308232f;
		const float yaw = std::atan2(forward[1], forward[0]) * 57.29577951308232f;
		if (!head_pose_bridge::apply_game_view_local(angles, delta_angles, pitch, yaw)) return false;
		++views;
		return true;
	}
	class component final : public component_interface
	{
	public:
		void post_unpack() override
		{
			scheduler::loop(tick, scheduler::pipeline::server);
			scheduler::loop([] {if (running && game::CL_IsCgameInitialized() && game::g_entities[0].client) tick_claymore();}, scheduler::pipeline::server);
			scheduler::loop([] {if (running && game::CL_IsCgameInitialized()) build_preview();}, scheduler::pipeline::main, 250ms);
			scene_models::on_submit(submit_preview);scene_models::on_prepare_placement(prepare_preview);fastfiles::on_pre_unload(retire_preview);
			scripting::on_level_start([] {pointer = -1;gesture_hand = -1;previous_weapon.clear();grips = {};plant = plant_phase::idle;plant_attack = false;floor_grips = {};plant_hand = -1;
				target = {};planting = {};plant_requested = false;});
			command::add("vr_air_support_status", [] {
				console::info("[VR air support] slot=%d active=%d pointer=%d selections=%llu cancels=%llu views=%llu restores=%llu claymore_slot=%d plants=%llu plant_phase=%d reason=%s\n",
					designator_slot().index, int(selected()), pointer.load(), selections.load(), cancels.load(), views.load(), restores.load(), claymore_slot().index, plants.load(), int(plant), reason.load());
				const auto c = claymore_slot();
				const auto ammo = c.weapon ? weapons::native_ammunition::observe_carried(game::g_entities[0].client, c.weapon) : weapons::native_ammunition::snapshot{};
				console::info("[VR claymore] valid=%d loaded=%d reserve=%d relocations=%llu target=%d ground=(%.1f,%.1f,%.1f) skip=%s relocation=%s preview=%s preview_frames=%llu\n", int(ammo.valid), int(ammo.loaded), int(ammo.reserve),
					relocations.load(), int(target.valid), target.ground[0], target.ground[1], target.ground[2], claymore_skip.load(),
					relocation_result.load(), preview_reason.load(), preview_frames.load());
			});
		}
		void pre_destroy() override {running = false;}
	};
}
REGISTER_COMPONENT(vr::gameplay::air_support::component)
