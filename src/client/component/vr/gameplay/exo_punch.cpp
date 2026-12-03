#include <std_include.hpp>
#include "exo_punch.hpp"
#include "exo_punch_policy.hpp"
#include "exo_punch_script.hpp"
#include "../settings.hpp"
#include "game/game.hpp"
#include "game/dvars.hpp"
#include "game/scripting/execution.hpp"
#ifndef MWR_NATIVE_HOST
#include "component/gsc/script_extension.hpp"
#include "component/gsc/script_loading.hpp"
#endif
#include "component/notifies.hpp"
#include "component/scripting.hpp"
#include "component/scheduler.hpp"
#include "component/command.hpp"
#include "component/console.hpp"
#include "loader/component_loader.hpp"
#include <utils/native_memory.hpp>

namespace vr::gameplay::cheats::exo_punch
{
    namespace
    {
        struct pending_hit
        {
            weapons::native_carry::world_key target{};
            std::uint64_t serial{};
            int time{};
            std::string weapon;
        };
        // One bounded claim per native actor; no saved script fields, raw actor
        // pointers or process-wide ragdoll state. Entity generations reject reuse.
        std::array<pending_hit,3998> pending;
        game::dvar_t* option{};
        bool ready{};
        std::uint64_t serial{},claims{},dispatches{};
        std::string reason="waiting for native death scripts";
#ifdef MWR_NATIVE_HOST
        // H1 CHECK_CLEAR_PARAMS; GET_BYTE 1; RETURN. The guard invokes the native
        // immediate-ragdoll helper, then supplies the same result as the H2 shim.
        const char completed_death[]="\x32\xa0\x01\x19";
        std::uint16_t official_ragdoll_token{};
        bool official_ragdoll()
        {
            // Native specialdeath owns the active flag, including checkpoint
            // restoration and mission eligibility; the menu request is not it.
            const auto value=scripting::get_object_variable(*game::levelEntityId,official_ragdoll_token);
            return value.is<int>() && value.as<int>()!=0;
        }
#endif
        bool configured() noexcept
        {
            const auto* vr=game::Dvar_FindVar("vr_enable");
            return ready && option && option->current.enabled && vr && vr->current.enabled;
        }
        bool truth(const scripting::script_value& value)
        {return value.is<int>() && value.as<int>()!=0;}
        bool death_guard()
        {
            // Native GSC deaths run in G_RunFrame, before the scheduler dispatcher.
            // This VM hook is the authority boundary; do not require the narrower
            // scheduler::server execution scope used by physical contact callers.
            if(!configured() || !*game::levelEntityId || !game::scr_VmPub->function_frame)return false;
            try
            {
                const auto local=game::scr_VmPub->function_frame->fs.localId;
                if(!local || local>=56320)return false;
                const auto self=game::scr_VarGlob->objectVariableValue[local].u.f.next;
                if(!self || self>=56320 || game::scr_VarGlob->objectVariableValue[self].w.type!=game::SCRIPT_ENTITY)return false;
                const scripting::entity actor{self};
                const auto ref=actor.get_entity_reference();
                if(ref.classnum || !ref.entnum || ref.entnum>=pending.size())return false;
                auto& hit=pending[ref.entnum];
                if(!hit.serial || hit.target!=weapons::native_carry::entity_key(ref.entnum))return false;
                int health{};
                if(!utils::native_memory::read_at(&game::g_entities[ref.entnum],0x184,health))return false;
                const auto attacker=actor.get(std::string("attacker"));
                const auto mod=actor.get(std::string("damagemod"));
                const auto weapon=actor.get(std::string("damageweapon"));
                const auto classname=actor.get(std::string("classname"));
                if(!weapon.is<std::string>() || !classname.is<std::string>())return false;
                const auto native_weapon=weapon.as<std::string>(),native_class=classname.as<std::string>();
                const auto attacker_ref=attacker.is<scripting::entity>()?
                    attacker.as<scripting::entity>().get_entity_reference():game::scr_entref_t{0xffff,0xffff};
                const bool player=!attacker_ref.entnum && !attacker_ref.classnum;
                const auto budget=actor.get(std::string("damagetaken"));
                const float damage=budget.is<int>()?float(budget.as<int>()):budget.is<float>()?budget.as<float>():0.f;
                if(!std::isfinite(damage) || damage<=0 || damage>100000)return false;
                const auto* ragdolls=game::Dvar_FindVar("ragdoll_enable");
                const bool immediate=actor.get(std::string("ragdoll_immediate")).get_raw().type!=game::SCRIPT_NONE ||
                    truth(actor.get(std::string("forceragdollimmediate")));
                const death_evidence evidence{game::CG_GetGameTime(0),health,
                    mod.is<std::string>() && mod.as<std::string>()=="MOD_MELEE"?8:0,
#ifdef MWR_NATIVE_HOST
                    true,official_ragdoll(),
#else
                    true,truth(scripting::get_object_variable(*game::levelEntityId,0xae66u)),
#endif
                    ragdolls && ((ragdolls->type==game::dvar_type::boolean && ragdolls->current.enabled) ||
                        (ragdolls->type==game::dvar_type::integer && ragdolls->current.integer!=0)),
                    player,immediate,native_weapon,native_class};
                const bool accepted=admits({hit.time,hit.weapon},evidence);
                // One death dispatch only, even if a later callback re-enters.
                hit={};
                if(accepted)
                {
#ifdef MWR_NATIVE_HOST
                    const auto previous=actor.get(std::string("ragdoll_directionscale"));
                    const auto location=actor.get(std::string("damagelocation"));
                    const auto restore=gsl::finally([&]{
                        actor.set(std::string("ragdoll_directionscale"),previous);
                        actor.set(std::string("damagelocation"),location);
                    });
                    if(previous.get_raw().type==game::SCRIPT_NONE)
                    {
                        const auto random=scripting::call("randomintrange",{2500,5000});
                        if(!random.is<int>())return false;
                        actor.set(std::string("ragdoll_directionscale"),std::clamp(int(damage/100)*random.as<int>(),2500,25000));
                    }
                    if(native_weapon=="riotshield")actor.set(std::string("damagelocation"),std::string("torso_upper"));
                    scripting::call_script_function(actor,"animscripts/death","doimmediateragdolldeath",{});
#endif
                    ++dispatches;
                }
                return accepted;
            }
            catch(const std::exception&){return false;}
        }
        void install()
        {
            ready=false;pending={};
            try
            {
                const auto native=scripting::get_function_pos("animscripts/death","specialdeath");
                (void)scripting::get_function_pos("animscripts/death","doimmediateragdolldeath");
#ifdef MWR_NATIVE_HOST
                // H1 specialdeath starts CHECK_CLEAR_PARAMS; EVAL_LEVEL_FIELD
                // token; JUMP_ON_FALSE_EXPR +9. Read its native active flag
                // (observed 0xc5ab), rather than retaining H2's 0xae66.
                const auto* bytes=reinterpret_cast<const std::uint8_t*>(native);
                if(bytes[0]!=0x32 || bytes[1]!=0x55 || bytes[4]!=0x4b || bytes[5]!=9 || bytes[6]!=0)
                    throw std::runtime_error("MWR native ragdoll flag signature rejected");
                std::memcpy(&official_ragdoll_token,native+2,sizeof(official_ragdoll_token));
                if(!official_ragdoll_token)throw std::runtime_error("MWR native ragdoll flag missing");
                const auto replacement=completed_death;
#else
                const auto replacement=scripting::get_function_pos(std::string(script_name),"exo_punch_death");
#endif
                notifies::set_gsc_hook(native,replacement,death_guard);
                ready=true;reason="native melee death boundary ready";
            }
            catch(const std::exception& e){reason=e.what();}
        }
    }
    bool active() noexcept
    {return scheduler::is_executing(scheduler::pipeline::server) && game::CL_IsCgameInitialized() && configured();}
    void record_hit(weapons::native_carry::world_key target) noexcept
    {
        if(!active() || target.entity<=0 || target.entity>=int(pending.size()) ||
            target!=weapons::native_carry::entity_key(target.entity))return;
        try
        {
            const scripting::entity actor{game::scr_entref_t{static_cast<unsigned short>(target.entity),0}};
            const auto weapon=actor.get(std::string("damageweapon"));
            const auto mod=actor.get(std::string("damagemod"));
            if(!weapon.is<std::string>() || !mod.is<std::string>() || mod.as<std::string>()!="MOD_MELEE")return;
            auto name=weapon.as<std::string>();
            if(name.empty() || name.size()>127)return;
            // Actor death attribution follows native selection: empty-handed
            // player melee is "none", not the chest knife's borrowed WeaponDef.
            // Freeze the native result AFTER this accepted lethal transaction,
            // then require the identical attribution at the deferred death hook.
            pending[target.entity]={target,++serial,game::CG_GetGameTime(0),std::move(name)};
            ++claims;
        }
        catch(const std::exception&){}
    }
    class component final:public component_interface
    {
        void post_unpack() override
        {
            option=dvars::register_bool(settings::exo_punch.name,settings::exo_punch.default_value,game::DVAR_FLAG_SAVED,
                "Boost player VR melee damage and lethal melee ragdoll impact; official Ragdoll Impact takes precedence");
#ifndef MWR_NATIVE_HOST
            gsc::register_virtual_source(std::string(script_name),std::string(script_source));
            gsc::add_function("vrexopunchdeath",[]{
                if(!game::scr_VmPub->outparamcount)return;
                const scripting::script_value value{game::scr_VmPub->top[0]};
                if(!value.is<scripting::entity>())return;
                // Keep the native helper intact. No global level flag, damage
                // callback, bullet policy or custom ragdoll implementation.
                scripting::call_script_function(value.as<scripting::entity>(),"animscripts/death","doimmediateragdolldeath",{});
            });
#endif
            scripting::on_level_start(install);
            scripting::on_shutdown([](bool,bool after){if(!after){ready=false;pending={};}});
            command::add("vr_exo_punch_status",[]{scheduler::once([]{
                console::info("[VR EXO punch] enabled=%d ready=%d claims=%llu death_dispatches=%llu reason=%s\n",
                    option->current.enabled,ready,claims,dispatches,reason.c_str());
            },scheduler::pipeline::server);});
        }
    };
}
REGISTER_COMPONENT(vr::gameplay::cheats::exo_punch::component)
