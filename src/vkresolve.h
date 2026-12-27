#pragma once
#include <d3d9.h>

// Optional DXVK Vulkan 1.2 depth/stencil MSAA resolve (compiles as no-op stubs without COMFY_VK_RESOLVE).
bool VkResolveSupported(IDirect3DDevice9* dev);
bool VkResolveDepth(IDirect3DDevice9* dev, IDirect3DSurface9* source, IDirect3DSurface9* target);
void VkResolveReset();
