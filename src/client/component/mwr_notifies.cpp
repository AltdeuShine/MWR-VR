#include <std_include.hpp>
#include "notifies.hpp"
#include "scripting.hpp"
#include "console.hpp"
#include "command.hpp"
#include "scheduler.hpp"
#include <utils/io.hpp>
#include "loader/component_loader.hpp"
#include <utils/hook.hpp>
#include <utils/hook_validation.hpp>

// MWR's native script redirects and damage filters. The H2 Lua callback host is
// deliberately excluded from this target; no H2 program-buffer/table addresses.
namespace notifies
{
    bool hook_enabled=true;
    namespace
    {
        struct redirect {const char* target{};gsc_hook_guard guard{};};
        std::unordered_map<const char*,redirect> redirects;
        std::vector<entity_damage_filter> filters;
        utils::hook::detour damage_hook;
        const char* replacement{};
        bool installed{};
        bool hooks_present{};
        std::uintptr_t first_source{},last_source{};
        void refresh_bounds()
        {
            first_source=UINTPTR_MAX;last_source=0;
            for(const auto& entry:redirects)
            {
                const auto source=reinterpret_cast<std::uintptr_t>(entry.first);
                first_source=std::min(first_source,source);last_source=std::max(last_source,source);
            }
            hooks_present=!redirects.empty();
        }
        bool execute(const char* pos)
        {
            const auto it=redirects.find(pos);
            const bool enabled=std::exchange(hook_enabled,true);
            if(!enabled || it==redirects.end() || (it->second.guard && !it->second.guard()))return false;
            replacement=it->second.target;
            return true;
        }
        void vm_stub(utils::hook::assembler& a)
        {
            const auto replace=a.new_label(),replay=a.new_label(),skip=a.new_label(),check=a.new_label();
            // No per-opcode C++ call until a level actually binds a redirect.
            a.push(rax);a.mov(rax,reinterpret_cast<int64_t>(&hooks_present));
            a.cmp(byte_ptr(rax),0);a.je(skip);
            a.mov(rax,reinterpret_cast<int64_t>(&first_source));a.cmp(r14,qword_ptr(rax));a.jb(skip);
            a.mov(rax,reinterpret_cast<int64_t>(&last_source));a.cmp(r14,qword_ptr(rax));a.ja(skip);
            a.pop(rax);a.jmp(check);
            a.bind(skip);a.pop(rax);a.jmp(replay);
            a.bind(check);
            a.pushad64();
            a.push(r8);a.push(r9);a.push(r10);a.push(r11);a.sub(rsp,96);
            for(int i=0;i<6;++i)a.movdqu(ptr(rsp,i*16),asmjit::x86::xmm(i));
            const auto restore=[&]{
                for(int i=0;i<6;++i)a.movdqu(asmjit::x86::xmm(i),ptr(rsp,i*16));
                a.add(rsp,96);a.pop(r11);a.pop(r10);a.pop(r9);a.pop(r8);a.popad64();
            };
            a.mov(rcx,r14);a.call_aligned(execute);a.test(al,al);a.jnz(replace);
            restore();a.jmp(replay);
            a.bind(replace);restore();
            a.push(rax);a.mov(rax,qword_ptr(reinterpret_cast<int64_t>(&replacement)));a.mov(r14,rax);a.pop(rax);
            a.bind(replay);
            // H1 0x1403CA145 (H2 0x1405C90A5), identical dispatch registers.
            a.movzx(r15d,byte_ptr(r14));a.inc(r14);a.mov(dword_ptr(rbp,0xa4),r15d);
            a.jmp(0x1403CA153);
        }
        bool damage(game::gentity_s* self,game::gentity_s* inflictor,game::gentity_s* attacker,
            const float* direction,const float* point,int amount,int flags,unsigned mod,
            game::Weapon weapon,bool alternate,unsigned a11,int location,unsigned model,unsigned part)
        {
            for(const auto filter:filters)amount=filter(self,attacker,amount,mod);
            if(!amount)return false;
            return damage_hook.invoke<bool>(self,inflictor,attacker,direction,point,amount,flags,
                mod,weapon,alternate,a11,location,model,part);
        }
        template<std::size_t N> bool verify(std::uintptr_t at,const std::uint8_t (&bytes)[N])
        {
            std::array<std::uint8_t,N> mask;mask.fill(255);
            return bool(utils::hook_validation::verify_masked_bytes(reinterpret_cast<void*>(at),{bytes,mask.data(),N}));
        }
    }
    void set_gsc_hook(const char* source,const char* target,gsc_hook_guard guard)
    {
        if(!installed || !source || !target)throw std::runtime_error("MWR native script hooks unavailable");
        redirects[source]={target,guard};
        refresh_bounds();
    }
    void clear_hook(const char* pos){redirects.erase(pos);refresh_bounds();}
    size_t get_hook_count(){return redirects.size();}
    void clear_callbacks(){}
    void add_entity_damage_filter(entity_damage_filter filter)
    {
        if(!installed || !filter)throw std::runtime_error("MWR native damage hook unavailable");
        if(std::find(filters.begin(),filters.end(),filter)==filters.end())filters.push_back(filter);
    }
    class component final:public component_interface
    {
        void post_unpack() override
        {
            constexpr std::uint8_t vm[]{0x45,0x0f,0xb6,0x3e,0x49,0xff,0xc6,0x44,0x89,0xbd,0xa4,0,0,0};
            constexpr std::uint8_t entry[]{0x40,0x53,0x55,0x56,0x57,0x41,0x54,0x41,0x57,0x48,0x81,0xec,0xd8,0x04,0,0};
            if(!verify(0x1403CA145,vm) || !verify(0x140296C30,entry))
                throw std::runtime_error("MWR native script/damage signature rejected");
            utils::hook::jump(0x1403CA145,utils::hook::assemble(vm_stub),true);
            damage_hook.create(0x140296C30,damage); // H2 0x1404BD2E0
            installed=true;
            scripting::on_shutdown([](bool free_scripts,bool after){if(free_scripts && !after){redirects.clear();hooks_present=false;}});
            console::info("[MWR notifies] native VM and damage hooks installed\n");
            command::add("vr_script_function",[](const command::params& args){
                if(args.size()!=3)return;
                const std::string file=args.get(1),function=args.get(2);
                scheduler::once([file,function]{
                    const auto it=scripting::script_function_table_sort.find(file);
                    if(it==scripting::script_function_table_sort.end()){console::info("[MWR script] file missing: %s\n",file.c_str());return;}
                    const char* begin{},*end{};
                    for(const auto& [name,pos]:it->second)if(name==function)begin=pos;
                    if(begin){for(const auto& entry:it->second){if(entry.second>begin && (!end || entry.second<end))end=entry.second;}}
                    if(!begin || !end || end-begin>65536){console::info("[MWR script] function bounds unavailable\n");return;}
                    utils::io::write_file("minidumps/mwr-script-function.bin",std::string(begin,end));
                    console::info("[MWR script] %s::%s address=%p bytes=%llu\n",file.c_str(),function.c_str(),begin,static_cast<unsigned long long>(end-begin));
                },scheduler::pipeline::server);
            });
        }
    };
}
REGISTER_COMPONENT(notifies::component)
