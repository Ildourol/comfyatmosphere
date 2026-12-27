// Stock DXVK rejects StretchRect from an MSAA depth surface to a texture level.
// Resolve sample zero on its graphics queue using Vulkan 1.2 depth/stencil resolve.
// The render thread owns this state. No D3D calls while the submission queue is locked.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "vkresolve.h"
#include "common.h"

#ifdef COMFY_VK_RESOLVE
#include <cstdint>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>

namespace
{
    // ABI prefixes from DXVK src/d3d9/d3d9_interfaces.h. Never assume a D3D9
    // implementation supports these interfaces without QueryInterface.
    struct __declspec(uuid("d56344f5-8d35-46fd-806d-94c351b472c1")) InteropImage : IUnknown
    {
        virtual HRESULT STDMETHODCALLTYPE GetVulkanImageInfo(VkImage*, VkImageLayout*, VkImageCreateInfo*) = 0;
    };
    struct __declspec(uuid("2eaa4b89-0107-4bdb-87f7-0f541c493ce0")) InteropDevice : IUnknown
    {
        virtual void STDMETHODCALLTYPE GetVulkanHandles(VkInstance*, VkPhysicalDevice*, VkDevice*) = 0;
        virtual void STDMETHODCALLTYPE GetSubmissionQueue(VkQueue*, uint32_t*, uint32_t*) = 0;
        virtual void STDMETHODCALLTYPE TransitionTextureLayout(InteropImage*, const VkImageSubresourceRange*,
                                                               VkImageLayout, VkImageLayout) = 0;
        virtual void STDMETHODCALLTYPE FlushRenderingCommands() = 0;
        virtual void STDMETHODCALLTYPE LockSubmissionQueue() = 0;
        virtual void STDMETHODCALLTYPE ReleaseSubmissionQueue() = 0;
    };

    struct Image
    {
        VkImage handle = {};
        VkImageLayout layout = {};
        VkImageCreateInfo desc = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    };

    bool Describe(IDirect3DSurface9* surface, Image& image)
    {
        InteropImage* interop = nullptr;
        if (FAILED(surface->QueryInterface(__uuidof(InteropImage), reinterpret_cast<void**>(&interop))) || !interop)
            return false;
        HRESULT hr = interop->GetVulkanImageInfo(&image.handle, &image.layout, &image.desc);
        interop->Release();
        const auto& d = image.desc;
        return SUCCEEDED(hr) && image.handle && image.layout != VK_IMAGE_LAYOUT_UNDEFINED &&
               d.imageType == VK_IMAGE_TYPE_2D && d.arrayLayers == 1 && d.mipLevels == 1 &&
               (d.usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) &&
               (d.format == VK_FORMAT_D24_UNORM_S8_UINT || d.format == VK_FORMAT_D32_SFLOAT_S8_UINT);
    }

    // Cached recordings per source/destination pair (sized for world, water, and
    // stealth scratch rotations without thrashing Drain()/QueueWaitIdle).
    // Reuse across frames without waiting for the GPU. Keep both surfaces alive.
    static constexpr unsigned kMaxSlots = 4;

    struct Recording
    {
        IDirect3DSurface9* surfaces[2] = {};
        VkImage images[2] = {};
        VkImageLayout layouts[2] = {};
        VkImageView views[2] = {};
        VkRenderPass pass = {};
        VkFramebuffer fb = {};
        VkCommandPool pool = {};
        VkCommandBuffer cmd = {};
        uint64_t lastUse = 0;
    };

#define DEVICE_FUNCTIONS(X) \
    X(CreateImageView) X(DestroyImageView) X(CreateRenderPass2) X(DestroyRenderPass) \
    X(CreateFramebuffer) X(DestroyFramebuffer) X(CreateCommandPool) X(DestroyCommandPool) \
    X(AllocateCommandBuffers) X(BeginCommandBuffer) X(EndCommandBuffer) \
    X(CmdBeginRenderPass) X(CmdEndRenderPass) X(QueueSubmit) X(QueueWaitIdle)

    struct Context
    {
        IDirect3DDevice9* d3dDevice = nullptr;   // compared only; not referenced
        InteropDevice* interop = nullptr;
        VkDevice device = {};
        VkQueue queue = {};
        uint32_t family = 0;
        Recording slots[kMaxSlots];
        uint64_t useTick = 0;
        bool failed = false;
#define DECLARE(name) PFN_vk##name name = nullptr;
        DEVICE_FUNCTIONS(DECLARE)
#undef DECLARE

        bool Init(IDirect3DDevice9* dev)
        {
            d3dDevice = dev;
            if (FAILED(dev->QueryInterface(__uuidof(InteropDevice), reinterpret_cast<void**>(&interop))) || !interop)
                return false;
            VkInstance instance = {};
            VkPhysicalDevice gpu = {};
            interop->GetVulkanHandles(&instance, &gpu, &device);
            interop->GetSubmissionQueue(&queue, nullptr, &family);
            HMODULE loader = GetModuleHandleW(L"vulkan-1.dll");
            if (!instance || !gpu || !device || !queue || !loader)
                return false;
            auto get = reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(loader, "vkGetInstanceProcAddr"));
            if (!get)
                return false;
            auto props = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties2>(get(instance, "vkGetPhysicalDeviceProperties2"));
            auto proc = reinterpret_cast<PFN_vkGetDeviceProcAddr>(get(instance, "vkGetDeviceProcAddr"));
            if (!props || !proc)
                return false;
            VkPhysicalDeviceDepthStencilResolveProperties modes = {
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_STENCIL_RESOLVE_PROPERTIES };
            VkPhysicalDeviceProperties2 info = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &modes };
            props(gpu, &info);
            if (info.properties.apiVersion < VK_API_VERSION_1_2 ||
                !(modes.supportedDepthResolveModes & modes.supportedStencilResolveModes & VK_RESOLVE_MODE_SAMPLE_ZERO_BIT))
                return false;
#define LOAD(name) name = reinterpret_cast<PFN_vk##name>(proc(device, "vk" #name)); if (!name) return false;
            DEVICE_FUNCTIONS(LOAD)
#undef LOAD
#undef DEVICE_FUNCTIONS
            Log("depth: DXVK interop ready on %s", info.properties.deviceName);
            return true;
        }

        void Drop(Recording& r)
        {
            if (r.pool && DestroyCommandPool && device) DestroyCommandPool(device, r.pool, nullptr);
            if (r.fb && DestroyFramebuffer && device) DestroyFramebuffer(device, r.fb, nullptr);
            if (r.pass && DestroyRenderPass && device) DestroyRenderPass(device, r.pass, nullptr);
            for (int i = 0; i < 2; ++i)
            {
                if (r.views[i] && DestroyImageView && device) DestroyImageView(device, r.views[i], nullptr);
                if (r.surfaces[i]) r.surfaces[i]->Release();
            }
            r = {};
        }

        void Drain()
        {
            bool any = false;
            for (const auto& r : slots)
                if (r.cmd) { any = true; break; }
            if (!any || !interop || !QueueWaitIdle)
                return;
            // Submit pending D3D work before waiting on the Vulkan queue.
            // Flushing while holding DXVK's submission lock can deadlock.
            interop->FlushRenderingCommands();
            interop->LockSubmissionQueue();
            QueueWaitIdle(queue);
            interop->ReleaseSubmissionQueue();
        }

        Recording& PickSlot()
        {
            unsigned chosen = 0;
            for (unsigned i = 0; i < kMaxSlots; ++i)
            {
                if (!slots[i].cmd)
                    return slots[i];
                if (slots[i].lastUse < slots[chosen].lastUse)
                    chosen = i;
            }
            return slots[chosen];
        }

        bool Record(Recording& r, const Image (&im)[2])
        {
            const auto& a = im[0].desc;
            const auto& b = im[1].desc;
            if (im[0].handle == im[1].handle || a.format != b.format || a.samples == VK_SAMPLE_COUNT_1_BIT ||
                b.samples != VK_SAMPLE_COUNT_1_BIT || a.extent.width != b.extent.width || a.extent.height != b.extent.height)
                return false;
            VkAttachmentDescription2 attachments[2] = {};
            VkAttachmentReference2 refs[2] = {};
            for (unsigned i = 0; i < 2; ++i)
            {
                r.images[i] = im[i].handle;
                r.layouts[i] = im[i].layout;
                VkImageViewCreateInfo v = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
                v.image = r.images[i];
                v.viewType = VK_IMAGE_VIEW_TYPE_2D;
                v.format = a.format;
                v.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, 0, 1, 0, 1 };
                if (CreateImageView(device, &v, nullptr, &r.views[i]) != VK_SUCCESS)
                    return false;
                auto& at = attachments[i];
                at.sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
                at.format = v.format;
                at.samples = im[i].desc.samples;
                at.loadOp = at.stencilLoadOp = i ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : VK_ATTACHMENT_LOAD_OP_LOAD;
                at.storeOp = at.stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
                at.initialLayout = at.finalLayout = im[i].layout;
                refs[i].sType = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
                refs[i].attachment = i;
                refs[i].layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
                refs[i].aspectMask = v.subresourceRange.aspectMask;
            }

            // An empty subpass loads the MSAA buffer and resolves at subpass end.
            // Keep the source intact: the water snapshot precedes more world draws.
            VkSubpassDescriptionDepthStencilResolve op = {
                VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_DEPTH_STENCIL_RESOLVE };
            op.depthResolveMode = op.stencilResolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
            op.pDepthStencilResolveAttachment = &refs[1];
            VkSubpassDescription2 sub = { VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_2, &op };
            sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
            sub.pDepthStencilAttachment = &refs[0];
            VkSubpassDependency2 deps[2] = {};
            for (unsigned i = 0; i < 2; ++i)
            {
                auto& dep = deps[i];
                dep.sType = VK_STRUCTURE_TYPE_SUBPASS_DEPENDENCY_2;
                dep.srcSubpass = i ? 0 : VK_SUBPASS_EXTERNAL;
                dep.dstSubpass = i ? VK_SUBPASS_EXTERNAL : 0;
                dep.srcStageMask = i ? VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT : VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
                dep.dstStageMask = i ? VK_PIPELINE_STAGE_ALL_COMMANDS_BIT : VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT;
                dep.srcAccessMask = dep.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
            }
            VkRenderPassCreateInfo2 pass = { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO_2 };
            pass.attachmentCount = 2;
            pass.pAttachments = attachments;
            pass.subpassCount = 1;
            pass.pSubpasses = &sub;
            pass.dependencyCount = 2;
            pass.pDependencies = deps;
            if (CreateRenderPass2(device, &pass, nullptr, &r.pass) != VK_SUCCESS)
                return false;
            VkFramebufferCreateInfo fb = { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
            fb.renderPass = r.pass;
            fb.attachmentCount = 2;
            fb.pAttachments = r.views;
            fb.width = a.extent.width;
            fb.height = a.extent.height;
            fb.layers = 1;
            if (CreateFramebuffer(device, &fb, nullptr, &r.fb) != VK_SUCCESS)
                return false;
            VkCommandPoolCreateInfo pool = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
            pool.queueFamilyIndex = family;
            if (CreateCommandPool(device, &pool, nullptr, &r.pool) != VK_SUCCESS)
                return false;
            VkCommandBufferAllocateInfo alloc = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
            alloc.commandPool = r.pool;
            alloc.commandBufferCount = 1;
            if (AllocateCommandBuffers(device, &alloc, &r.cmd) != VK_SUCCESS)
                return false;
            VkCommandBufferBeginInfo begin = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
            begin.flags = VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT;
            if (BeginCommandBuffer(r.cmd, &begin) != VK_SUCCESS)
                return false;
            VkRenderPassBeginInfo rp = { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
            rp.renderPass = r.pass;
            rp.framebuffer = r.fb;
            rp.renderArea.extent = { fb.width, fb.height };
            CmdBeginRenderPass(r.cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
            CmdEndRenderPass(r.cmd);
            return EndCommandBuffer(r.cmd) == VK_SUCCESS;
        }

        bool Submit(Recording& r)
        {
            VkSubmitInfo submit = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
            submit.commandBufferCount = 1;
            submit.pCommandBuffers = &r.cmd;
            interop->LockSubmissionQueue();
            const VkResult result = QueueSubmit(queue, 1, &submit, VK_NULL_HANDLE);
            interop->ReleaseSubmissionQueue();
            return result == VK_SUCCESS;
        }
    };
    Context g_vk;

    bool Disable(IDirect3DDevice9* dev, const char* reason)
    {
        Log("depth: DXVK MSAA fallback unavailable until reset (%s)", reason);
        VkResolveReset();
        g_vk.d3dDevice = dev;
        g_vk.failed = true;
        return false;
    }
}

bool VkResolveSupported(IDirect3DDevice9* dev)
{
    if (!dev)
        return false;
    if (g_vk.d3dDevice && g_vk.d3dDevice != dev)
        VkResolveReset();
    if (g_vk.failed)
        return false;
    if (!g_vk.interop && !g_vk.Init(dev))
    {
        Disable(dev, "device interop or Vulkan 1.2 resolve support");
        return false;
    }
    return true;
}

bool VkResolveDepth(IDirect3DDevice9* dev, IDirect3DSurface9* source, IDirect3DSurface9* target)
{
    if (!dev || !source || !target)
        return false;
    if (g_vk.d3dDevice && g_vk.d3dDevice != dev)
        VkResolveReset();
    if (g_vk.failed)
        return false;
    if (!g_vk.interop && !g_vk.Init(dev))
        return Disable(dev, "device interop or Vulkan 1.2 resolve support");
    g_vk.interop->FlushRenderingCommands();
    Image im[2];
    if (!Describe(source, im[0]) || !Describe(target, im[1]))
        return Disable(dev, "depth image interop");
    for (auto& r : g_vk.slots)
    {
        if (r.surfaces[0] == source && r.surfaces[1] == target &&
            r.images[0] == im[0].handle && r.images[1] == im[1].handle &&
            r.layouts[0] == im[0].layout && r.layouts[1] == im[1].layout)
        {
            r.lastUse = ++g_vk.useTick;
            return g_vk.Submit(r) || Disable(dev, "queue submission");
        }
    }

    Recording& slot = g_vk.PickSlot();
    if (slot.cmd)
    {
        g_vk.Drain();
        g_vk.Drop(slot);
    }
    if (!g_vk.Record(slot, im))
        return Disable(dev, "render pass or depth format");
    source->AddRef();
    target->AddRef();
    slot.surfaces[0] = source;
    slot.surfaces[1] = target;
    slot.lastUse = ++g_vk.useTick;
    Log("depth: recorded Vulkan %ux MSAA depth resolve at %ux%u", unsigned(im[0].desc.samples),
        im[0].desc.extent.width, im[0].desc.extent.height);
    return g_vk.Submit(slot) || Disable(dev, "queue submission");
}

void VkResolveReset()
{
    g_vk.Drain();
    for (auto& r : g_vk.slots)
        g_vk.Drop(r);
    if (g_vk.interop)
        g_vk.interop->Release();
    g_vk = {};
}
#else
bool VkResolveSupported(IDirect3DDevice9*) { return false; }
bool VkResolveDepth(IDirect3DDevice9*, IDirect3DSurface9*, IDirect3DSurface9*) { return false; }
void VkResolveReset() {}
#endif
