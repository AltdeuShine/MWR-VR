#include <std_include.hpp>

#include "openvr_vulkan.hpp"

#include "component/d3d11.hpp"

#include <atomic>
#include <format>

namespace vr::openvr_vulkan
{
	namespace
	{
		Microsoft::WRL::ComPtr<IDXGIVkInteropDevice1> current;
		std::atomic<IDXGIVkInteropDevice1*> guard{};
		VkInstance instance{};
		VkPhysicalDevice physical{};
		VkDevice device{};
		VkQueue queue{};
		std::uint32_t queue_family{};
	}

	bool activate(ID3D11Device* const game_device) noexcept
	{
		deactivate();
		Microsoft::WRL::ComPtr<IDXGIVkInteropDevice1> interop;
		if (!game_device || FAILED(game_device->QueryInterface(IID_PPV_ARGS(&interop))) || !interop) return false;
		interop->GetVulkanHandles(&instance, &physical, &device);
		std::uint32_t queue_index{};
		interop->GetSubmissionQueue1(&queue, &queue_index, &queue_family);
		if (!instance || !physical || !device || !queue) return false;
		current = interop;
		guard.store(current.Get(), std::memory_order_release);
		return true;
	}

	void deactivate() noexcept
	{
		guard.store(nullptr, std::memory_order_release);
		current.Reset();
		instance = {};
		physical = {};
		device = {};
		queue = {};
		queue_family = 0;
	}

	bool active() noexcept { return guard.load(std::memory_order_acquire) != nullptr; }

	bool check_device(vr::IVRCompositor* const compositor, vr::IVRSystem* const system,
		std::string& extensions, std::string& error) noexcept
	{
		if (!compositor || !system || !active())
		{
			error = "DXVK Vulkan binding is unavailable";
			return false;
		}
		std::uint64_t output{};
		system->GetOutputDevice(&output, vr::TextureType_Vulkan, instance);
		if (output && output != reinterpret_cast<std::uint64_t>(physical))
		{
			error = std::format("SteamVR renders on Vulkan GPU 0x{:x}; DXVK uses 0x{:x}",
				output, reinterpret_cast<std::uint64_t>(physical));
			return false;
		}
		extensions.assign(1024, '\0');
		const auto size = compositor->GetVulkanDeviceExtensionsRequired(physical, extensions.data(),
			static_cast<std::uint32_t>(extensions.size()));
		extensions.resize(size ? size - 1 : 0);
		return true;
	}

	queue_lock::queue_lock(const bool flush) noexcept : interop_(guard.load(std::memory_order_acquire))
	{
		if (!interop_) return;
		if (flush)
		{
			const auto gpu = d3d11::acquire_gpu_queue_interop(d3d11::gpu_queue_client::openvr);
			interop_->FlushRenderingCommands();
		}
		interop_->LockSubmissionQueue();
	}

	queue_lock::~queue_lock()
	{
		if (interop_) interop_->ReleaseSubmissionQueue();
	}

	texture::texture(ID3D11Texture2D* const source, const vr::EColorSpace color_space) noexcept
		: interop_(guard.load(std::memory_order_acquire))
	{
		if (!interop_ || !source || FAILED(source->QueryInterface(IID_PPV_ARGS(&surface_))) || !surface_) return;
		VkImage image{};
		VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
		if (FAILED(surface_->GetVulkanImageInfo(&image, &layout_, &info)) || !image) return;
		range_ = {VK_IMAGE_ASPECT_COLOR_BIT, 0, info.mipLevels, 0, info.arrayLayers};
		data_.m_nImage = reinterpret_cast<std::uint64_t>(image);
		data_.m_pDevice = device;
		data_.m_pPhysicalDevice = physical;
		data_.m_pInstance = instance;
		data_.m_pQueue = queue;
		data_.m_nQueueFamilyIndex = queue_family;
		data_.m_nWidth = info.extent.width;
		data_.m_nHeight = info.extent.height;
		data_.m_nFormat = static_cast<std::uint32_t>(info.format);
		data_.m_nSampleCount = static_cast<std::uint32_t>(info.samples);
		texture_ = {&data_, vr::TextureType_Vulkan, color_space};
		{
			// vrclient copies from the image with a transfer command on DXVK's queue.
			const auto gpu = d3d11::acquire_gpu_queue_interop(d3d11::gpu_queue_client::openvr);
			if (layout_ != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)
			{
				interop_->TransitionSurfaceLayout(surface_.Get(), &range_, layout_,
					VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
				transitioned_ = true;
			}
			interop_->FlushRenderingCommands();
		}
		interop_->LockSubmissionQueue();
		locked_ = true;
	}

	texture::~texture()
	{
		if (locked_) interop_->ReleaseSubmissionQueue();
		if (transitioned_)
		{
			const auto gpu = d3d11::acquire_gpu_queue_interop(d3d11::gpu_queue_client::openvr);
			interop_->TransitionSurfaceLayout(surface_.Get(), &range_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, layout_);
		}
	}
}
