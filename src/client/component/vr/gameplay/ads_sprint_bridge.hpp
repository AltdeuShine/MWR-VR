#pragma once
#include <asmjit/x86/x86assembler.h>
#include <array>
#include <cstdint>

namespace vr::gameplay::ads_sprint
{
	enum class boundary : std::uint32_t { sustain_flags, sustain_buttons, start_buttons, start_flags };
	inline constexpr std::uint32_t ads_flag = 0x10, ads_button = 0x800;
	inline constexpr std::uint32_t sprint_flag = 0x4000, ads_slow_walk_flag = 0x40;
	// PM updates sprint before deriving the ADS slow-walk flag. Suppress only
	// that derived penalty while native sprint is actually active; a sprint
	// button alone must not bypass ordinary aiming speed or native eligibility.
	inline constexpr std::uint32_t movement_flags(std::uint32_t native_flags, bool enabled) noexcept
	{
		return enabled && (native_flags & sprint_flag)
			? native_flags & ~ads_slow_walk_flag : native_flags;
	}
	inline constexpr bool button_boundary(boundary point) noexcept
	{ return point == boundary::sustain_buttons || point == boundary::start_buttons; }
	inline constexpr std::uint32_t filter_mask(std::uint32_t mask, boundary point, bool enabled) noexcept
	{ return enabled ? mask & ~(button_boundary(point) ? ads_button : ads_flag) : mask; }

	// Native callers (MWR 0x1404A143B..; H2 68FBA1) rely on this leaf preserving RCX: the next
	// CALL to PM_CheckDuck does not reload pmove. A normal C++ detour only obeys
	// the public Win64 ABI and can leave RCX pointing at PS instead. Preserve the
	// original leaf's complete outgoing volatile state around our post-policy.
	// The returned literal offset is filled with the prepared MinHook trampoline
	// before enabling the detour; no original state is changed before that CALL.
	inline std::size_t emit_slow_walk_bridge(asmjit::x86::Assembler& a,
		std::uintptr_t policy, std::uintptr_t original = 0)
	{
		using namespace asmjit::x86;
		const auto native = a.new_label();
		a.sub(rsp, 0x28);
		a.call(qword_ptr(native));
		a.pushfq(); a.sub(rsp, 0xd8);
		const Gp registers[]{rax, rcx, rdx, r8, r9, r10, r11};
		for (int i = 0; i < 7; ++i) a.mov(qword_ptr(rsp, 0x20 + i * 8), registers[i]);
		for (int i = 0; i < 6; ++i) a.movdqu(xmmword_ptr(rsp, 0x60 + i * 16), xmm(i));
		a.mov(rax, policy); a.call(rax);
		for (int i = 0; i < 6; ++i) a.movdqu(xmm(i), xmmword_ptr(rsp, 0x60 + i * 16));
		for (int i = 0; i < 7; ++i) a.mov(registers[i], qword_ptr(rsp, 0x20 + i * 8));
		a.push(qword_ptr(rsp, 0xd8)); a.popfq();
		a.lea(rsp, ptr(rsp, 0x108)); a.ret();
		a.bind(native);
		const auto literal = a.offset(); a.embed_uint64(original);
		return literal;
	}

	struct native_site
	{
		std::uintptr_t address, resume, blocked, alternate;
		std::array<std::uint8_t, 10> bytes;
		std::size_t size;
	};
	// MWR SP: PM sprint continuation (0x14049DC30, "stop sprint") and start
	// (0x14049DCE0, "cannot start") predicates, called from PM_UpdateSprint
	// 0x14049EF90. Same tests as H2 (0x14068C112/15C/1FB/21C) with H1 registers:
	// the flag mask is built at run time ((~flags>>7)&0x8000|0x18) in EAX.
	// Verify every site before installing any of them. RBX is the PS at all four.
	inline constexpr std::array sites{
		// test [rcx+0x54],eax ; jne stop
		native_site{0x14049DC50, 0x14049DC55, 0x14049DCC5, 0, {0x85,0x41,0x54,0x75,0x70}, 5},
		// test edi,edx ; jne stop ; mov ecx,[rbx+0x2a4] (weapon state; H2 +0x2c0)
		native_site{0x14049DC97, 0x14049DCA1, 0x14049DCC5, 0, {0x85,0xd7,0x75,0x2a,0x8b,0x8b,0xa4,0x02,0,0}, 10},
		// test edi,ecx ; jne refuse ; mov eax,edx
		native_site{0x14049DD3B, 0x14049DD41, 0x14049DCF6, 0, {0x85,0xcf,0x75,0xb7,0x8b,0xc2}, 6},
		// test edx,eax ; jne refuse ; bt edx,13 ; jnc other
		native_site{0x14049DD4E, 0x14049DD58, 0x14049DCF6, 0x14049DD6B, {0x85,0xc2,0x75,0xa4,0x0f,0xba,0xe2,0x0d,0x73,0x13}, 10}};

	// Entered by JMP with the native RSP aligned to 16. The callback receives
	// (PS, original mask, tested value, boundary), returns their filtered AND.
	// No PS/command writes. Preserve all GPRs/SIMD lanes; only the original TEST
	// flags and explicitly displaced native instructions may change state.
	inline void emit_bridge(asmjit::x86::Assembler& a, boundary point, std::uintptr_t policy,
		std::uintptr_t resume, std::uintptr_t blocked, std::uintptr_t alternate = 0)
	{
		using namespace asmjit::x86;
		const auto reject = a.new_label(), done = a.new_label(), other = a.new_label();
		const auto resume_address = a.new_label(), blocked_address = a.new_label(), alternate_address = a.new_label();
		a.sub(rsp, 0xc0);
		const Gp registers[]{rax, rcx, rdx, r8, r9, r10, r11};
		for (int i = 0; i < 7; ++i) a.mov(qword_ptr(rsp, 0x20 + i * 8), registers[i]);
		for (int i = 0; i < 6; ++i) a.movdqu(xmmword_ptr(rsp, 0x60 + i * 16), xmm(i));
		// Tested value -> R8D and mask -> EDX (value first: start_flags tests EDX).
		switch (point)
		{
		case boundary::sustain_flags: a.mov(r8d, dword_ptr(rbx, 0x54)); a.mov(edx, eax); break;
		case boundary::sustain_buttons: a.mov(r8d, edi); break;
		case boundary::start_buttons: a.mov(r8d, edi); a.mov(edx, ecx); break;
		case boundary::start_flags: a.mov(r8d, edx); a.mov(edx, eax); break;
		}
		a.mov(rcx, rbx);
		a.mov(r9d, static_cast<std::uint32_t>(point));
		a.mov(rax, policy); a.call(rax); a.test(eax, eax);
		for (int i = 0; i < 6; ++i) a.movdqu(xmm(i), xmmword_ptr(rsp, 0x60 + i * 16));
		for (int i = 0; i < 7; ++i) a.mov(registers[i], qword_ptr(rsp, 0x20 + i * 8));
		a.lea(rsp, ptr(rsp, 0xc0));
		a.jnz(reject);
		if (point == boundary::sustain_buttons) a.mov(ecx, dword_ptr(rbx, 0x2a4));
		if (point == boundary::start_buttons) a.mov(eax, edx);
		if (point == boundary::start_flags) { a.bt(edx, 13); a.jnc(other); }
		a.bind(done); a.jmp(qword_ptr(resume_address));
		a.bind(reject); a.jmp(qword_ptr(blocked_address));
		if (point == boundary::start_flags) { a.bind(other); a.jmp(qword_ptr(alternate_address)); }
		a.bind(resume_address); a.embed_uint64(resume);
		a.bind(blocked_address); a.embed_uint64(blocked);
		if (point == boundary::start_flags) { a.bind(alternate_address); a.embed_uint64(alternate); }
	}
}
