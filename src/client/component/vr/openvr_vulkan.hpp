#pragma once

#include "dxvk_interop.hpp"

#include <openvr.h>
#include <wrl/client.h>

#include <string>

// DXVK game device -> OpenVR over TextureType_Vulkan.
// DXVK cannot share D3D11 textures on Windows, so SteamVR cannot open the
// game's D3D11 eye textures. Like Proton's vrclient wrapper, each texture is
// handed to the compositor as its DXVK VkImage: transition it to
// TRANSFER_SRC_OPTIMAL, flush DXVK's CS thread, hold the submission queue
// lock across the OpenVR call (vrclient records its copy on DXVK's queue),
// then transition back. The compositor runs in explicit timing mode with
// application post-present handoff, so WaitGetPoses never touches the queue.
namespace vr::openvr_vulkan
{
	// True when the game device is DXVK; binds its Vulkan handles.
	[[nodiscard]] bool activate(ID3D11Device* device) noexcept;
	void deactivate() noexcept;
	[[nodiscard]] bool active() noexcept;

	// Session preflight: SteamVR's Vulkan output device must be DXVK's.
	[[nodiscard]] bool check_device(vr::IVRCompositor* compositor, vr::IVRSystem* system,
		std::string& extensions, std::string& error) noexcept;

	// Holds DXVK's submission queue (after an optional CS flush).
	class queue_lock
	{
	public:
		explicit queue_lock(bool flush) noexcept;
		~queue_lock();
		queue_lock(const queue_lock&) = delete;
		queue_lock& operator=(const queue_lock&) = delete;
	private:
		IDXGIVkInteropDevice1* interop_{};
	};

	// One D3D11 texture lent to an OpenVR call as a Vulkan texture.
	class texture
	{
	public:
		texture(ID3D11Texture2D* source, vr::EColorSpace color_space) noexcept;
		~texture();
		texture(const texture&) = delete;
		texture& operator=(const texture&) = delete;
		explicit operator bool() const noexcept { return locked_; }
		[[nodiscard]] vr::Texture_t* get() noexcept { return &texture_; }
	private:
		Microsoft::WRL::ComPtr<IDXGIVkInteropSurface> surface_{};
		IDXGIVkInteropDevice1* interop_{};
		VkImageLayout layout_{};
		VkImageSubresourceRange range_{};
		vr::VRVulkanTextureData_t data_{};
		vr::Texture_t texture_{};
		bool transitioned_{};
		bool locked_{};
	};
}
