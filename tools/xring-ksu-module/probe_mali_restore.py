#!/usr/bin/env python3
"""Read-only Mali-G2-Ultra-NX probe: tests whether transitioning an explicit
DRM_FORMAT_MOD_LINEAR VkImage over HOST_ALLOCATION_EXT (mt=12) from
VK_IMAGE_LAYOUT_UNDEFINED -> VK_IMAGE_LAYOUT_GENERAL preserves 100% of host
bytes without Keep::Restore (save/restore copies + synchronous GPU stall)."""
import ctypes
import os
import struct

vk = ctypes.CDLL("/system/lib64/libvulkan.so")


class VkApplicationInfo(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_int), ("pNext", ctypes.c_void_p),
        ("pApplicationName", ctypes.c_char_p), ("applicationVersion", ctypes.c_uint32),
        ("pEngineName", ctypes.c_char_p), ("engineVersion", ctypes.c_uint32),
        ("apiVersion", ctypes.c_uint32),
    ]


class VkInstanceCreateInfo(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("flags", ctypes.c_uint32),
        ("pApplicationInfo", ctypes.POINTER(VkApplicationInfo)),
        ("enabledLayerCount", ctypes.c_uint32), ("ppEnabledLayerNames", ctypes.POINTER(ctypes.c_char_p)),
        ("enabledExtensionCount", ctypes.c_uint32), ("ppEnabledExtensionNames", ctypes.POINTER(ctypes.c_char_p)),
    ]


class VkDeviceQueueCreateInfo(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("flags", ctypes.c_uint32),
        ("queueFamilyIndex", ctypes.c_uint32), ("queueCount", ctypes.c_uint32),
        ("pQueuePriorities", ctypes.POINTER(ctypes.c_float)),
    ]


class VkDeviceCreateInfo(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("flags", ctypes.c_uint32),
        ("queueCreateInfoCount", ctypes.c_uint32), ("pQueueCreateInfos", ctypes.POINTER(VkDeviceQueueCreateInfo)),
        ("enabledLayerCount", ctypes.c_uint32), ("ppEnabledLayerNames", ctypes.POINTER(ctypes.c_char_p)),
        ("enabledExtensionCount", ctypes.c_uint32), ("ppEnabledExtensionNames", ctypes.POINTER(ctypes.c_char_p)),
        ("pEnabledFeatures", ctypes.c_void_p),
    ]


class VkExternalMemoryImageCreateInfo(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("handleTypes", ctypes.c_uint32)]


class VkSubresourceLayout(ctypes.Structure):
    _fields_ = [
        ("offset", ctypes.c_uint64), ("size", ctypes.c_uint64), ("rowPitch", ctypes.c_uint64),
        ("arrayPitch", ctypes.c_uint64), ("depthPitch", ctypes.c_uint64),
    ]


class VkImageDrmFormatModifierExplicitCreateInfoEXT(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_int), ("pNext", ctypes.c_void_p),
        ("drmFormatModifier", ctypes.c_uint64),
        ("drmFormatModifierPlaneCount", ctypes.c_uint32),
        ("pPlaneLayouts", ctypes.POINTER(VkSubresourceLayout)),
    ]


class VkExtent3D(ctypes.Structure):
    _fields_ = [("width", ctypes.c_uint32), ("height", ctypes.c_uint32), ("depth", ctypes.c_uint32)]


class VkImageCreateInfo(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("flags", ctypes.c_uint32),
        ("imageType", ctypes.c_int), ("format", ctypes.c_int), ("extent", VkExtent3D),
        ("mipLevels", ctypes.c_uint32), ("arrayLayers", ctypes.c_uint32), ("samples", ctypes.c_uint32),
        ("tiling", ctypes.c_int), ("usage", ctypes.c_uint32), ("sharingMode", ctypes.c_int),
        ("queueFamilyIndexCount", ctypes.c_uint32), ("pQueueFamilyIndices", ctypes.c_void_p),
        ("initialLayout", ctypes.c_int),
    ]


class VkBufferCreateInfo(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("flags", ctypes.c_uint32),
        ("size", ctypes.c_uint64), ("usage", ctypes.c_uint32), ("sharingMode", ctypes.c_int),
        ("queueFamilyIndexCount", ctypes.c_uint32), ("pQueueFamilyIndices", ctypes.c_void_p),
    ]


class VkMemoryRequirements(ctypes.Structure):
    _fields_ = [("size", ctypes.c_uint64), ("alignment", ctypes.c_uint64), ("memoryTypeBits", ctypes.c_uint32)]


class VkImportMemoryHostPointerInfoEXT(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("handleType", ctypes.c_uint32), ("pHostPointer", ctypes.c_void_p)]


class VkMemoryAllocateInfo(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("allocationSize", ctypes.c_uint64), ("memoryTypeIndex", ctypes.c_uint32)]


class VkMappedMemoryRange(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("memory", ctypes.c_uint64), ("offset", ctypes.c_uint64), ("size", ctypes.c_uint64)]


class VkCommandPoolCreateInfo(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("flags", ctypes.c_uint32), ("queueFamilyIndex", ctypes.c_uint32)]


class VkCommandBufferAllocateInfo(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("commandPool", ctypes.c_uint64), ("level", ctypes.c_int), ("commandBufferCount", ctypes.c_uint32)]


class VkCommandBufferBeginInfo(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("flags", ctypes.c_uint32), ("pInheritanceInfo", ctypes.c_void_p)]


class VkImageSubresourceLayers(ctypes.Structure):
    _fields_ = [("aspectMask", ctypes.c_uint32), ("mipLevel", ctypes.c_uint32), ("baseArrayLayer", ctypes.c_uint32), ("layerCount", ctypes.c_uint32)]


class VkOffset3D(ctypes.Structure):
    _fields_ = [("x", ctypes.c_int32), ("y", ctypes.c_int32), ("z", ctypes.c_int32)]


class VkBufferImageCopy(ctypes.Structure):
    _fields_ = [
        ("bufferOffset", ctypes.c_uint64), ("bufferRowLength", ctypes.c_uint32), ("bufferImageHeight", ctypes.c_uint32),
        ("imageSubresource", VkImageSubresourceLayers), ("imageOffset", VkOffset3D), ("imageExtent", VkExtent3D),
    ]


class VkImageSubresourceRange(ctypes.Structure):
    _fields_ = [("aspectMask", ctypes.c_uint32), ("baseMipLevel", ctypes.c_uint32), ("levelCount", ctypes.c_uint32), ("baseArrayLayer", ctypes.c_uint32), ("layerCount", ctypes.c_uint32)]


class VkImageMemoryBarrier(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_int), ("pNext", ctypes.c_void_p),
        ("srcAccessMask", ctypes.c_uint32), ("dstAccessMask", ctypes.c_uint32),
        ("oldLayout", ctypes.c_int), ("newLayout", ctypes.c_int),
        ("srcQueueFamilyIndex", ctypes.c_uint32), ("dstQueueFamilyIndex", ctypes.c_uint32),
        ("image", ctypes.c_uint64), ("subresourceRange", VkImageSubresourceRange),
    ]


class VkSubmitInfo(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_int), ("pNext", ctypes.c_void_p),
        ("waitSemaphoreCount", ctypes.c_uint32), ("pWaitSemaphores", ctypes.c_void_p), ("pWaitDstStageMask", ctypes.c_void_p),
        ("commandBufferCount", ctypes.c_uint32), ("pCommandBuffers", ctypes.POINTER(ctypes.c_void_p)),
        ("signalSemaphoreCount", ctypes.c_uint32), ("pSignalSemaphores", ctypes.c_void_p),
    ]


vk.vkBindBufferMemory.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_uint64, ctypes.c_uint64]
vk.vkBindImageMemory.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_uint64, ctypes.c_uint64]
vk.vkMapMemory.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_uint64, ctypes.c_uint64, ctypes.c_uint32, ctypes.c_void_p]
vk.vkUnmapMemory.argtypes = [ctypes.c_void_p, ctypes.c_uint64]
vk.vkFreeMemory.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_void_p]
vk.vkDestroyBuffer.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_void_p]
vk.vkDestroyImage.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_void_p]
vk.vkGetImageMemoryRequirements.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_void_p]
vk.vkCmdCopyImageToBuffer.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_int, ctypes.c_uint64, ctypes.c_uint32, ctypes.c_void_p]
vk.vkCmdPipelineBarrier.argtypes = [
    ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_uint32,
    ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint32, ctypes.c_void_p,
]

app = VkApplicationInfo(sType=0, apiVersion=(1 << 22) | (3 << 12))
ici = VkInstanceCreateInfo(sType=1, pApplicationInfo=ctypes.pointer(app))
inst = ctypes.c_void_p()
assert vk.vkCreateInstance(ctypes.byref(ici), None, ctypes.byref(inst)) == 0

cnt = ctypes.c_uint32(1)
pdev = ctypes.c_void_p()
vk.vkEnumeratePhysicalDevices(inst, ctypes.byref(cnt), ctypes.byref(pdev))

prio = ctypes.c_float(1.0)
qci = VkDeviceQueueCreateInfo(sType=2, queueFamilyIndex=0, queueCount=1, pQueuePriorities=ctypes.pointer(prio))
exts = (ctypes.c_char_p * 2)(b"VK_EXT_external_memory_host", b"VK_EXT_image_drm_format_modifier")
dci = VkDeviceCreateInfo(
    sType=3, queueCreateInfoCount=1, pQueueCreateInfos=ctypes.pointer(qci),
    enabledExtensionCount=2, ppEnabledExtensionNames=exts,
)
dev = ctypes.c_void_p()
assert vk.vkCreateDevice(pdev, ctypes.byref(dci), None, ctypes.byref(dev)) == 0
queue = ctypes.c_void_p()
vk.vkGetDeviceQueue(dev, 0, 0, ctypes.byref(queue))

# Readback destination buffer on mt=8 (HOST_COHERENT)
SIZE = 65536
W, H = 64, 64
dst_bci = VkBufferCreateInfo(sType=12, size=SIZE, usage=0x3)
dst_buf = ctypes.c_uint64()
assert vk.vkCreateBuffer(dev, ctypes.byref(dst_bci), None, ctypes.byref(dst_buf)) == 0
dst_ai = VkMemoryAllocateInfo(sType=5, allocationSize=SIZE, memoryTypeIndex=8)
dst_mem = ctypes.c_uint64()
assert vk.vkAllocateMemory(dev, ctypes.byref(dst_ai), None, ctypes.byref(dst_mem)) == 0
assert vk.vkBindBufferMemory(dev, dst_buf, dst_mem, 0) == 0
dst_ptr = ctypes.c_void_p()
assert vk.vkMapMemory(dev, dst_mem, 0, SIZE, 0, ctypes.byref(dst_ptr)) == 0

cpci = VkCommandPoolCreateInfo(sType=39, flags=0x2, queueFamilyIndex=0)
pool = ctypes.c_uint64()
assert vk.vkCreateCommandPool(dev, ctypes.byref(cpci), None, ctypes.byref(pool)) == 0
cbai = VkCommandBufferAllocateInfo(sType=40, commandPool=pool, level=0, commandBufferCount=1)
cb = ctypes.c_void_p()
assert vk.vkAllocateCommandBuffers(dev, ctypes.byref(cbai), ctypes.byref(cb)) == 0

libc = ctypes.CDLL(None)
libc.mmap.restype = ctypes.c_void_p
libc.mmap.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_long]

fd = os.memfd_create("m2v_restore_probe")
os.ftruncate(fd, SIZE)
src_ptr = libc.mmap(None, SIZE, 3, 0x01, fd, 0)

# Import host memory on mt=12 (HOST_CACHED, in 0x1040)
imp = VkImportMemoryHostPointerInfoEXT(sType=1000178000, handleType=0x80, pHostPointer=src_ptr)
ai = VkMemoryAllocateInfo(sType=5, pNext=ctypes.addressof(imp), allocationSize=SIZE, memoryTypeIndex=12)
src_mem = ctypes.c_uint64()
assert vk.vkAllocateMemory(dev, ctypes.byref(ai), None, ctypes.byref(src_mem)) == 0
mapped = ctypes.c_void_p()
assert vk.vkMapMemory(dev, src_mem, 0, SIZE, 0, ctypes.byref(mapped)) == 0
assert mapped.value == src_ptr

expected = struct.pack("<" + "I" * (W * H), *[0xA5000000 | i for i in range(W * H)])
zero16k = b"\x00" * (W * H * 4)

cases = [
    # (label, tiling, use_ext, use_mod, usage, new_layout)
    ("drm_mod_linear+ext+sampled(->GEN)", 1000158000, True, True, 0x7, 1),
    ("drm_mod_linear+ext+color_att(->GEN)", 1000158000, True, True, 0x17, 1),
    ("drm_mod_linear+ext+sampled(->SHAD_RO)", 1000158000, True, True, 0x7, 5),
    ("linear+no_ext+sampled(->GEN)", 1, False, False, 0x7, 1),
    ("linear+no_ext+color_att(->GEN)", 1, False, False, 0x17, 1),
]

for label, tiling, use_ext, use_mod, usage, new_layout in cases:
    # Fill host memory with deterministic 16 KiB pattern and flush
    ctypes.memmove(src_ptr, expected, len(expected))
    ctypes.memmove(dst_ptr.value, zero16k, len(zero16k))
    rng = VkMappedMemoryRange(sType=6, memory=src_mem, offset=0, size=SIZE)
    vk.vkFlushMappedMemoryRanges(dev, 1, ctypes.byref(rng))

    plane = VkSubresourceLayout(offset=0, size=0, rowPitch=W * 4, arrayPitch=0, depthPitch=0)
    mod_ci = VkImageDrmFormatModifierExplicitCreateInfoEXT(
        sType=1000158004, pNext=0, drmFormatModifier=0,
        drmFormatModifierPlaneCount=1, pPlaneLayouts=ctypes.pointer(plane),
    )
    emi = VkExternalMemoryImageCreateInfo(
        sType=1000072001, pNext=ctypes.addressof(mod_ci) if use_mod else 0, handleTypes=0x80,
    )
    pnext = ctypes.addressof(emi) if use_ext else (ctypes.addressof(mod_ci) if use_mod else 0)
    ici_img = VkImageCreateInfo(
        sType=14, pNext=pnext, imageType=1, format=44, extent=VkExtent3D(W, H, 1),
        mipLevels=1, arrayLayers=1, samples=1, tiling=tiling,
        usage=usage, sharingMode=0, initialLayout=0,  # UNDEFINED!
    )
    img = ctypes.c_uint64()
    r_ci = vk.vkCreateImage(dev, ctypes.byref(ici_img), None, ctypes.byref(img))
    if r_ci != 0:
        print(f"{label}: create_err={r_ci}")
        continue
    req = VkMemoryRequirements()
    vk.vkGetImageMemoryRequirements(dev, img, ctypes.byref(req))
    r_bind = vk.vkBindImageMemory(dev, img, src_mem, 0)
    if r_bind != 0:
        print(f"{label}: bits={hex(req.memoryTypeBits)} bind_err={r_bind}")
        vk.vkDestroyImage(dev, img, None)
        continue

    vk.vkResetCommandBuffer(cb, 0)
    bi = VkCommandBufferBeginInfo(sType=42, flags=1)
    vk.vkBeginCommandBuffer(cb, ctypes.byref(bi))
    # Transition UNDEFINED -> new_layout WITHOUT any save/restore copy!
    imb = VkImageMemoryBarrier(
        sType=45, srcAccessMask=0, dstAccessMask=0x800,
        oldLayout=0, newLayout=new_layout,
        srcQueueFamilyIndex=0xFFFFFFFF, dstQueueFamilyIndex=0xFFFFFFFF,
        image=img, subresourceRange=VkImageSubresourceRange(1, 0, 1, 0, 1),
    )
    vk.vkCmdPipelineBarrier(cb, 0x1, 0x1000, 0, 0, None, 0, None, 1, ctypes.byref(imb))
    bic = VkBufferImageCopy(
        bufferOffset=0, bufferRowLength=0, bufferImageHeight=0,
        imageSubresource=VkImageSubresourceLayers(1, 0, 0, 1),
        imageOffset=VkOffset3D(0, 0, 0), imageExtent=VkExtent3D(W, H, 1),
    )
    vk.vkCmdCopyImageToBuffer(cb, img, new_layout, dst_buf, 1, ctypes.byref(bic))
    vk.vkEndCommandBuffer(cb)

    si = VkSubmitInfo(sType=4, commandBufferCount=1, pCommandBuffers=ctypes.pointer(cb))
    r_sub = vk.vkQueueSubmit(queue, 1, ctypes.byref(si), 0)
    r_wait = vk.vkQueueWaitIdle(queue)
    vk.vkInvalidateMappedMemoryRanges(dev, 1, ctypes.byref(rng))

    host_after = ctypes.string_at(src_ptr, len(expected))
    gpu_after = ctypes.string_at(dst_ptr.value, len(expected))
    host_ok = (host_after == expected)
    gpu_ok = (gpu_after == expected)
    print(f"{label}: bits={hex(req.memoryTypeBits)} sz={req.size} sub={r_sub} wait={r_wait} host_intact={host_ok} gpu_intact={gpu_ok}")
    vk.vkDestroyImage(dev, img, None)

vk.vkUnmapMemory(dev, src_mem)
vk.vkFreeMemory(dev, src_mem, None)
os.close(fd)
