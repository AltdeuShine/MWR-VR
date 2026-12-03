#include <std_include.hpp>
#include "component/vr/native_render_contract.hpp"
#include "desktop_mirror.hpp"
#include "desktop_mirror_layout.hpp"
#include "recording_frame.hpp"
#include "stabilization.hpp"
#include "native_render_session.hpp"
#include "engine_backend_probe.hpp"
#include "component/console.hpp"
#include "component/d3d11.hpp"
#include "game/game.hpp"
#include <d3dcompiler.h>
#include <atomic>

namespace vr::desktop_mirror
{
	namespace
	{
		std::atomic<state> last_state{state::idle};
		std::atomic_uint64_t draws{}, last_pair{};
		std::atomic_int32_t last_result{};
		std::atomic<float> requested_fov{}, effective_fov{};
		std::atomic_bool fov_limited{};
		std::atomic<float> smoothing_strength{},correction_fraction{1};
		thread_local pose_filter::filter camera_filter;
		thread_local std::uint64_t camera_generation{};
		thread_local std::array<float,3> camera_viewport{};
		struct source_view
		{
			Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
			Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
		};
		struct mirror_resources
		{
			std::uint64_t generation{};
			Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
			Microsoft::WRL::ComPtr<ID3D11PixelShader> shader;
			Microsoft::WRL::ComPtr<ID3D11PixelShader> stabilized_shader;
			Microsoft::WRL::ComPtr<ID3D11Buffer> constants,previous_constants;
			bool stabilized{};
			std::array<source_view, 2> sources;
			std::size_t next_source{};
			HRESULT error{S_OK};
		};
		// ImGui executes these draw callbacks synchronously on this same owner
		// before returning to H2. No SRV in the draw list can be evicted mid-draw.
		thread_local mirror_resources resources;

		void bind_linear_eye_shader(const ImDrawList*, const ImDrawCmd*)
		{
			resources.context->PSSetShader(resources.stabilized?resources.stabilized_shader.Get():resources.shader.Get(), nullptr, 0);
			if(resources.stabilized)
			{
				resources.context->PSGetConstantBuffers(0,1,&resources.previous_constants);
				auto* buffer=resources.constants.Get();resources.context->PSSetConstantBuffers(0,1,&buffer);
			}
		}
		void restore_constants(const ImDrawList*, const ImDrawCmd*)
		{
			if(resources.stabilized){auto* previous=resources.previous_constants.Get();resources.context->PSSetConstantBuffers(0,1,&previous);resources.previous_constants.Reset();}
		}
		bool prepare_stabilization(ID3D11ShaderResourceView* view,const stabilized_view& transform)
		{
			resources.stabilized=false;
			if(!transform.valid)return true;
			Microsoft::WRL::ComPtr<ID3D11Device> device;view->GetDevice(&device);
			if(!resources.stabilized_shader)
			{
				Microsoft::WRL::ComPtr<ID3DBlob> code,errors;
				const D3D_SHADER_MACRO macros[]{{"STABILIZED","1"},{nullptr,nullptr}};
				resources.error=D3DCompile(pixel_shader,sizeof(pixel_shader)-1,"h2v-stabilized-mirror",macros,nullptr,"main","ps_4_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
				if(SUCCEEDED(resources.error))resources.error=device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&resources.stabilized_shader);
				if(FAILED(resources.error))return false;
				D3D11_BUFFER_DESC desc{};desc.ByteWidth=48;desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
				resources.error=device->CreateBuffer(&desc,nullptr,&resources.constants);
				if(FAILED(resources.error))return false;
			}
			std::array<std::array<float,4>,3> rows{};
			for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)rows[i][j]=transform.uv_transform[i][j];
			resources.context->UpdateSubresource(resources.constants.Get(),0,nullptr,rows.data(),0,0);
			resources.stabilized=true;return true;
		}

		ID3D11ShaderResourceView* prepare(const native_render_session::desktop_eye& eye)
		{
			if (resources.generation != eye.generation)
			{
				resources = {};
				resources.generation = eye.generation;
			}
			if (FAILED(resources.error)) return nullptr;
			Microsoft::WRL::ComPtr<ID3D11Device> device;
			eye.texture->GetDevice(&device);
			if (!resources.shader)
			{
				Microsoft::WRL::ComPtr<ID3DBlob> code, errors;
				resources.error = D3DCompile(pixel_shader, sizeof(pixel_shader) - 1,
					"h2v-desktop-right-eye", nullptr, nullptr, "main", "ps_4_0",
					D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
				if (FAILED(resources.error) && errors) console::error("[VR] desktop mirror shader: %s\n",
					static_cast<const char*>(errors->GetBufferPointer()));
				if (SUCCEEDED(resources.error)) resources.error = device->CreatePixelShader(
					code->GetBufferPointer(), code->GetBufferSize(), nullptr, &resources.shader);
				if (FAILED(resources.error)) return nullptr;
				device->GetImmediateContext(&resources.context);
			}
			for (const auto& source : resources.sources)
				if (source.texture.Get() == eye.texture.Get()) return source.view.Get();
			auto& source = resources.sources[resources.next_source++ % resources.sources.size()];
			source = {};
			source.texture = eye.texture;
			resources.error = device->CreateShaderResourceView(source.texture.Get(), nullptr, &source.view);
			return source.view.Get();
		}
	}

	void draw(const float horizontal_fov)
	{
		const auto* viewport = ImGui::GetMainViewport();
		bool mirror_ready{};
		const auto publish = gsl::finally([&] {
			recording_frame::publish_viewport(mirror_ready ? viewport->Size.x : 0,
				mirror_ready ? viewport->Size.y : 0,horizontal_fov);
		});
		// Native menus/console are still needed on the desktop. They are not a
		// third scene render and must remain usable while the HMD is unavailable.
		if (!game::CL_IsCgameInitialized() || *game::keyCatchers != 0)
		{
			camera_filter.reset();
			last_state.store(state::ui, std::memory_order_relaxed);
			return;
		}
		static const game::dvar_t* paused{};
		if (!paused) paused = game::Dvar_FindVar("cl_paused");
		if (!paused || paused->current.integer != 0)
		{
			camera_filter.reset();
			last_state.store(state::ui, std::memory_order_relaxed);
			return;
		}
		const auto eye = native_render_session::active().right_eye_for_desktop();
		if (!eye.texture)
		{
			camera_filter.reset();
			last_state.store(state::waiting_eye, std::memory_order_relaxed);
			return;
		}

		const auto crop = eye.recording_crop ? eye.recording_crop : project(eye.projection, eye.width, eye.height,
			viewport->Size.x, viewport->Size.y, horizontal_fov);
		requested_fov.store(horizontal_fov, std::memory_order_relaxed);
		effective_fov.store(crop.horizontal_fov, std::memory_order_relaxed);
		fov_limited.store(crop.limited, std::memory_order_relaxed);
		if (!crop)
		{
			camera_filter.reset();
			last_state.store(state::invalid_view, std::memory_order_relaxed);
			return;
		}
		const float amount=stabilization::settings().desktop.amount();
		smoothing_strength.store(amount,std::memory_order_relaxed);
		stabilized_view stabilized;
		const std::array<float,3> current_viewport{viewport->Size.x,viewport->Size.y,horizontal_fov};
		if(camera_generation!=eye.generation || camera_viewport!=current_viewport)
		{camera_filter.reset();camera_generation=eye.generation;camera_viewport=current_viewport;}
		if(std::isfinite(amount) && amount>0)
		{
			if(!eye.camera.valid){camera_filter.reset();last_state.store(state::invalid_view);return;}
			const auto filtered=camera_filter.update({{},pose_filter::transpose(eye.camera.axes)},eye.pair_id,
				eye.camera.epoch,eye.camera.at,amount,pose_filter::desktop);
			stabilized=stabilize(eye.projection,crop,eye.width,eye.height,eye.camera.axes,
				pose_filter::transpose(filtered.orientation),eye.recording_crop);
			if(!stabilized.valid){camera_filter.reset();last_state.store(state::invalid_view);return;}
			effective_fov.store(stabilized.horizontal_fov,std::memory_order_relaxed);
			correction_fraction.store(stabilized.correction_fraction,std::memory_order_relaxed);
		}
		else {camera_filter.reset();correction_fraction.store(1,std::memory_order_relaxed);}
		const auto previous_error = resources.error;
		auto* const view = prepare(eye);
		if (!view || !prepare_stabilization(view,stabilized))
		{
			last_result.store(resources.error, std::memory_order_relaxed);
			last_state.store(state::failed, std::memory_order_relaxed);
			if (SUCCEEDED(previous_error)) console::error(
				"[VR] desktop right-eye mirror failed: HRESULT=0x%08X (HMD transport unchanged)\n",
				static_cast<unsigned>(resources.error));
			return;
		}
		// The existing GUI hook must still be drawing H2's desktop target 1.
		// Refuse other destinations (especially eye/offscreen targets), and drop
		// this temporary backbuffer reference immediately; never cache it across ResizeBuffers.
		Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
		resources.context->OMGetRenderTargets(1, &target, nullptr);
		ID3D11RenderTargetView* desktop_target{};
		std::memcpy(&desktop_target, reinterpret_cast<const void*>(
			native_render_contract::target_registry_base + native_render_contract::target_registry_stride + 8),
			sizeof(desktop_target));
		D3D11_RENDER_TARGET_VIEW_DESC description{};
		if (target) target->GetDesc(&description);
		if (!target || target.Get() != desktop_target || description.Format != DXGI_FORMAT_R8G8B8A8_UNORM)
		{
			last_state.store(state::wrong_target, std::memory_order_relaxed);
			return;
		}

		auto* const draw_list = ImGui::GetBackgroundDrawList();
		const auto origin = viewport->Pos;
		draw_list->PushClipRect(origin,
			{origin.x + viewport->Size.x, origin.y + viewport->Size.y}, true);
		draw_list->AddCallback(bind_linear_eye_shader, nullptr);
		draw_list->AddImage(view, origin,
			{origin.x + viewport->Size.x, origin.y + viewport->Size.y},
			stabilized.valid?ImVec2{0,0}:ImVec2{crop.u0,crop.v0}, stabilized.valid?ImVec2{1,1}:ImVec2{crop.u1,crop.v1});
		draw_list->AddCallback(restore_constants,nullptr);
		draw_list->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
		draw_list->PopClipRect();
		last_pair.store(eye.pair_id, std::memory_order_relaxed);
		draws.fetch_add(1, std::memory_order_relaxed);
		last_result.store(S_OK, std::memory_order_relaxed);
		last_state.store(state::drawing, std::memory_order_relaxed);
		mirror_ready=true;
	}

	void draw_present(const d3d11::present_event& event,const float horizontal_fov)
	{
		float display_width{},display_height{};
		const auto publish=gsl::finally([&]{recording_frame::publish_viewport(display_width,display_height,horizontal_fov);});
		// MWR has no H2 ImGui owner. Record a single eye-copy draw at the real
		// swapchain boundary and restore every immediate-context state afterwards.
		if(!event.swap_chain || !event.graphics || !game::CL_IsCgameInitialized() || *game::keyCatchers)
		{last_state=state::ui;return;}
		const auto* paused=game::Dvar_FindVar("cl_paused");
		if(paused && paused->current.integer){last_state=state::ui;return;}
		const auto eye=native_render_session::active().right_eye_for_desktop();
		if(!eye.texture){last_state=state::waiting_eye;return;}
		Microsoft::WRL::ComPtr<ID3D11Texture2D> back;
		if(FAILED(event.swap_chain->GetBuffer(0,IID_PPV_ARGS(&back))))return;
		D3D11_TEXTURE2D_DESC desc{};back->GetDesc(&desc);
		if(desc.Format!=DXGI_FORMAT_R8G8B8A8_UNORM && desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM)
		{last_state=state::wrong_target;return;}
		const auto crop=eye.recording_crop?eye.recording_crop:project(eye.projection,eye.width,eye.height,
			float(desc.Width),float(desc.Height),horizontal_fov);
		requested_fov=horizontal_fov;effective_fov=crop.horizontal_fov;fov_limited=crop.limited;
		if(!crop){last_state=state::invalid_view;return;}
		const float amount=stabilization::settings().desktop.amount();smoothing_strength=amount;
		stabilized_view stabilized;
		const std::array<float,3> viewport{float(desc.Width),float(desc.Height),horizontal_fov};
		if(camera_generation!=eye.generation || camera_viewport!=viewport)
		{camera_filter.reset();camera_generation=eye.generation;camera_viewport=viewport;}
		if(amount>0)
		{
			if(!eye.camera.valid){camera_filter.reset();last_state=state::invalid_view;return;}
			const auto filtered=camera_filter.update({{},pose_filter::transpose(eye.camera.axes)},eye.pair_id,
				eye.camera.epoch,eye.camera.at,amount,pose_filter::desktop);
			stabilized=stabilize(eye.projection,crop,eye.width,eye.height,eye.camera.axes,
				pose_filter::transpose(filtered.orientation),eye.recording_crop);
			if(!stabilized.valid){last_state=state::invalid_view;return;}
			correction_fraction=stabilized.correction_fraction;
		}
		else {camera_filter.reset();correction_fraction=1;}
		auto* view=prepare(eye);
		if(!view || !prepare_stabilization(view,stabilized)){last_state=state::failed;last_result=resources.error;return;}
		struct native_resources
		{
			std::uint64_t generation{};
			Microsoft::WRL::ComPtr<ID3D11DeviceContext> deferred;
			Microsoft::WRL::ComPtr<ID3D11VertexShader> vertex;
			Microsoft::WRL::ComPtr<ID3D11Buffer> crop;
			Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler;
		};
		thread_local native_resources native;
		auto* device=event.graphics.device.Get();
		if(native.generation!=eye.generation){native={};native.generation=eye.generation;}
		if(!native.vertex)
		{
			constexpr char vertex[]=R"(
cbuffer Crop : register(b0) {float4 crop;};
struct output_vertex {float4 position:SV_POSITION;float4 color:COLOR0;float2 uv:TEXCOORD0;};
output_vertex main(uint id:SV_VertexID) {
 float2 p=float2((id<<1)&2,id&2);output_vertex o;
 o.position=float4(p*float2(2,-2)+float2(-1,1),0,1);o.color=1;
 o.uv=lerp(crop.xy,crop.zw,p);return o;
})";
			Microsoft::WRL::ComPtr<ID3DBlob> code;
			HRESULT hr=D3DCompile(vertex,sizeof(vertex)-1,"mwr-desktop-mirror",nullptr,nullptr,"main","vs_4_0",0,0,&code,nullptr);
			if(SUCCEEDED(hr))hr=device->CreateDeferredContext(0,&native.deferred);
			if(SUCCEEDED(hr))hr=device->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&native.vertex);
			D3D11_BUFFER_DESC buffer{};buffer.ByteWidth=16;buffer.Usage=D3D11_USAGE_DEFAULT;buffer.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
			if(SUCCEEDED(hr))hr=device->CreateBuffer(&buffer,nullptr,&native.crop);
			D3D11_SAMPLER_DESC sampler{};sampler.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
			sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sampler.MaxLOD=D3D11_FLOAT32_MAX;
			if(SUCCEEDED(hr))hr=device->CreateSamplerState(&sampler,&native.sampler);
			if(FAILED(hr)){native={};last_state=state::failed;last_result=hr;return;}
		}
		Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
		HRESULT hr=device->CreateRenderTargetView(back.Get(),nullptr,&target);
		if(FAILED(hr)){last_state=state::failed;last_result=hr;return;}
		auto* dc=native.deferred.Get();dc->ClearState();
		const std::array<float,4> uv=stabilized.valid?std::array<float,4>{0,0,1,1}:std::array<float,4>{crop.u0,crop.v0,crop.u1,crop.v1};
		dc->UpdateSubresource(native.crop.Get(),0,nullptr,uv.data(),0,0);
		auto* cb=native.crop.Get();dc->VSSetConstantBuffers(0,1,&cb);
		dc->VSSetShader(native.vertex.Get(),nullptr,0);
		dc->PSSetShader(resources.stabilized?resources.stabilized_shader.Get():resources.shader.Get(),nullptr,0);
		if(resources.stabilized){cb=resources.constants.Get();dc->PSSetConstantBuffers(0,1,&cb);}
		auto* sampler=native.sampler.Get();dc->PSSetSamplers(0,1,&sampler);dc->PSSetShaderResources(0,1,&view);
		auto* rtv=target.Get();dc->OMSetRenderTargets(1,&rtv,nullptr);
		D3D11_VIEWPORT vp{0,0,float(desc.Width),float(desc.Height),0,1};dc->RSSetViewports(1,&vp);
		dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);dc->Draw(3,0);
		Microsoft::WRL::ComPtr<ID3D11CommandList> commands;hr=dc->FinishCommandList(FALSE,&commands);
		if(FAILED(hr)){last_state=state::failed;last_result=hr;return;}
		event.graphics.context->ExecuteCommandList(commands.Get(),TRUE);
		display_width=float(desc.Width);display_height=float(desc.Height);
		last_pair=eye.pair_id;++draws;last_result=S_OK;last_state=state::drawing;
	}

	report get_report() noexcept
	{
		return {last_state.load(std::memory_order_relaxed), draws.load(std::memory_order_relaxed),
			last_pair.load(std::memory_order_relaxed), last_result.load(std::memory_order_relaxed),
			requested_fov.load(std::memory_order_relaxed), effective_fov.load(std::memory_order_relaxed),
			fov_limited.load(std::memory_order_relaxed),smoothing_strength.load(std::memory_order_relaxed),
			correction_fraction.load(std::memory_order_relaxed)};
	}
	const char* to_string(const state value) noexcept
	{
		switch (value)
		{
		case state::idle: return "idle";
		case state::ui: return "desktop_ui";
		case state::waiting_eye: return "waiting_right_eye";
		case state::invalid_view: return "invalid_projection_or_extent";
		case state::wrong_target: return "not_sdr_desktop_target";
		case state::failed: return "failed";
		case state::drawing: return "drawing";
		default: return "unknown";
		}
	}
}
