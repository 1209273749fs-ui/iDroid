#!/usr/bin/env python3
"""Read-only Mali-G2-Ultra-NX probe: tests linear VkImage memoryTypeBits and
zero-copy binding against HOST_ALLOCATION_EXT imports on mt=14, mt=12, and mt=6
with real GPU vkCmdCopyImageToBuffer pixel readback."""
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


class VkPhysicalDeviceBufferDeviceAddressFeatures(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_int), ("pNext", ctypes.c_void_p),
        ("bufferDeviceAddress", ctypes.c_uint32),
        ("bufferDeviceAddressCaptureReplay", ctypes.c_uint32),
        ("bufferDeviceAddressMultiDevice", ctypes.c_uint32),
    ]


class VkDeviceCreateInfo(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("flags", ctypes.c_uint32),
        ("queueCreateInfoCount", ctypes.c_uint32), ("pQueueCreateInfos", ctypes.POINTER(VkDeviceQueueCreateInfo)),
        ("enabledLayerCount", ctypes.c_uint32), ("ppEnabledLayerNames", ctypes.POINTER(ctypes.c_char_p)),
        ("enabledExtensionCount", ctypes.c_uint32), ("ppEnabledExtensionNames", ctypes.POINTER(ctypes.c_char_p)),
        ("pEnabledFeatures", ctypes.c_void_p),
    ]


class VkExternalMemoryBufferCreateInfo(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("handleTypes", ctypes.c_uint32)]


class VkExternalMemoryImageCreateInfo(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("handleTypes", ctypes.c_uint32)]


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


class VkImageSubresource(ctypes.Structure):
    _fields_ = [("aspectMask", ctypes.c_uint32), ("mipLevel", ctypes.c_uint32), ("arrayLayer", ctypes.c_uint32)]


class VkSubresourceLayout(ctypes.Structure):
    _fields_ = [
        ("offset", ctypes.c_uint64), ("size", ctypes.c_uint64), ("rowPitch", ctypes.c_uint64),
        ("arrayPitch", ctypes.c_uint64), ("depthPitch", ctypes.c_uint64),
    ]


class VkImportMemoryHostPointerInfoEXT(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("handleType", ctypes.c_uint32), ("pHostPointer", ctypes.c_void_p)]


class VkMemoryAllocateFlagsInfo(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("flags", ctypes.c_uint32), ("deviceMask", ctypes.c_uint32)]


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
vk.vkGetImageSubresourceLayout.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_void_p, ctypes.c_void_p]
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
en = (ctypes.c_char_p * 1)(b"VK_EXT_external_memory_host")
bda = VkPhysicalDeviceBufferDeviceAddressFeatures(sType=1000257000, bufferDeviceAddress=1)
dci = VkDeviceCreateInfo(
    sType=3, pNext=ctypes.addressof(bda),
    queueCreateInfoCount=1, pQueueCreateInfos=ctypes.pointer(qci),
    enabledExtensionCount=1, ppEnabledExtensionNames=en,
)
dev = ctypes.c_void_p()
assert vk.vkCreateDevice(pdev, ctypes.byref(dci), None, ctypes.byref(dev)) == 0
queue = ctypes.c_void_p()
vk.vkGetDeviceQueue(dev, 0, 0, ctypes.byref(queue))

# 1. Inspect linear VkImage memoryTypeBits (with & without external HOST_ALLOCATION; initialLayout=0!)
for ext in (False, True):
    for label, usage in [("sampled_xfer", 0x7), ("color_att_all", 0x17)]:
        emi = VkExternalMemoryImageCreateInfo(sType=1000072001, handleTypes=0x80)
        ici_img = VkImageCreateInfo(
            sType=14, pNext=ctypes.addressof(emi) if ext else 0,
            imageType=1, format=44, extent=VkExtent3D(64, 64, 1),
            mipLevels=1, arrayLayers=1, samples=1, tiling=1,
            usage=usage, sharingMode=0, initialLayout=0,
        )
        img = ctypes.c_uint64()
        r = vk.vkCreateImage(dev, ctypes.byref(ici_img), None, ctypes.byref(img))
        if r == 0:
            req = VkMemoryRequirements()
            vk.vkGetImageMemoryRequirements(dev, img, ctypes.byref(req))
            sub = VkImageSubresource(aspectMask=1, mipLevel=0, arrayLayer=0)
            lay = VkSubresourceLayout()
            vk.vkGetImageSubresourceLayout(dev, img, ctypes.byref(sub), ctypes.byref(lay))
            print(f"linImg[ext={ext},{label}]: bits={hex(req.memoryTypeBits)} sz={req.size} al={req.alignment} pitch={lay.rowPitch}")
            vk.vkDestroyImage(dev, img, None)
        else:
            print(f"linImg[ext={ext},{label}]: err={r}")

# 2. Readback buffer on mt=8 (HOST_COHERENT)
dst_bci = VkBufferCreateInfo(sType=12, size=65536, usage=0x3)
dst_buf = ctypes.c_uint64()
assert vk.vkCreateBuffer(dev, ctypes.byref(dst_bci), None, ctypes.byref(dst_buf)) == 0
dst_ai = VkMemoryAllocateInfo(sType=5, allocationSize=65536, memoryTypeIndex=8)
dst_mem = ctypes.c_uint64()
assert vk.vkAllocateMemory(dev, ctypes.byref(dst_ai), None, ctypes.byref(dst_mem)) == 0
assert vk.vkBindBufferMemory(dev, dst_buf, dst_mem, 0) == 0
dst_ptr = ctypes.c_void_p()
assert vk.vkMapMemory(dev, dst_mem, 0, 65536, 0, ctypes.byref(dst_ptr)) == 0

cpci = VkCommandPoolCreateInfo(sType=39, flags=0x2, queueFamilyIndex=0)
pool = ctypes.c_uint64()
assert vk.vkCreateCommandPool(dev, ctypes.byref(cpci), None, ctypes.byref(pool)) == 0
cbai = VkCommandBufferAllocateInfo(sType=40, commandPool=pool, level=0, commandBufferCount=1)
cb = ctypes.c_void_p()
assert vk.vkAllocateCommandBuffers(dev, ctypes.byref(cbai), ctypes.byref(cb)) == 0

libc = ctypes.CDLL(None)
libc.mmap.restype = ctypes.c_void_p
libc.mmap.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_long]

class VkBufferCopy(ctypes.Structure):
    _fields_ = [("srcOffset", ctypes.c_uint64), ("dstOffset", ctypes.c_uint64), ("size", ctypes.c_uint64)]

vk.vkCmdCopyBuffer.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_uint64, ctypes.c_uint32, ctypes.c_void_p]

fd = os.memfd_create("m2v_img_test")
os.ftruncate(fd, 65536)
src_ptr = libc.mmap(None, 65536, 3, 0x01, fd, 0)

# 3. Test mt=14, mt=12, mt=6: HOST_ALLOCATION_EXT import + buffer GPU copy + linear image GPU copy!
# For mt=6, test BOTH without flush (to verify real CPU-GPU hardware coherence) and with flush.
for idx, (mt, do_flush, ext_img) in enumerate([
    (14, True, True),
    (12, True, True),
    (12, True, False),
    (6, False, True),
    (6, True, True),
]):
    pat = (0xCAFE0000 + idx, 0x12340000 + idx, 0xA5A50000 + idx, 0xDEAD0000 + idx)
    ctypes.memmove(src_ptr, struct.pack("<IIII", *pat), 16)
    imp = VkImportMemoryHostPointerInfoEXT(sType=1000178000, handleType=0x80, pHostPointer=ctypes.c_void_p(src_ptr))
    fl = VkMemoryAllocateFlagsInfo(sType=1000060000, pNext=ctypes.addressof(imp), flags=0x2)
    ai = VkMemoryAllocateInfo(sType=5, pNext=ctypes.addressof(fl), allocationSize=65536, memoryTypeIndex=mt)
    mem = ctypes.c_uint64()
    ra = vk.vkAllocateMemory(dev, ctypes.byref(ai), None, ctypes.byref(mem))
    if ra != 0:
        print(f"mt={mt}(flush={do_flush},extImg={ext_img}): alloc={ra}")
        continue
    mp = ctypes.c_void_p()
    rm = vk.vkMapMemory(dev, mem, 0, 65536, 0, ctypes.byref(mp))
    same = (rm == 0 and mp.value == src_ptr)
    if rm == 0 and do_flush:
        mr = VkMappedMemoryRange(sType=6, memory=mem, offset=0, size=65536)
        vk.vkFlushMappedMemoryRanges(dev, 1, ctypes.byref(mr))
    # Buffer bind + GPU copy
    emb = VkExternalMemoryBufferCreateInfo(sType=1000072000, handleTypes=0x80)
    bci = VkBufferCreateInfo(sType=12, pNext=ctypes.addressof(emb), size=65536, usage=0x201ff)
    buf = ctypes.c_uint64()
    rb_c = vk.vkCreateBuffer(dev, ctypes.byref(bci), None, ctypes.byref(buf))
    rb_b = vk.vkBindBufferMemory(dev, buf, mem, 0) if rb_c == 0 else -999
    buf_ok = False
    if rb_b == 0:
        ctypes.memset(dst_ptr.value, 0, 64)
        bi = VkCommandBufferBeginInfo(sType=42, flags=1)
        vk.vkBeginCommandBuffer(cb, ctypes.byref(bi))
        bc = VkBufferCopy(srcOffset=0, dstOffset=0, size=16)
        vk.vkCmdCopyBuffer(cb, buf, dst_buf, 1, ctypes.byref(bc))
        vk.vkEndCommandBuffer(cb)
        si = VkSubmitInfo(sType=4, commandBufferCount=1, pCommandBuffers=ctypes.pointer(cb))
        if vk.vkQueueSubmit(queue, 1, ctypes.byref(si), ctypes.c_uint64(0)) == 0 and vk.vkQueueWaitIdle(queue) == 0:
            got = struct.unpack("<IIII", ctypes.string_at(dst_ptr.value, 16))
            buf_ok = (got == pat)
    # Linear image bind + GPU copy to dst_buf
    emi = VkExternalMemoryImageCreateInfo(sType=1000072001, handleTypes=0x80)
    ici_img = VkImageCreateInfo(
        sType=14, pNext=ctypes.addressof(emi) if ext_img else 0,
        imageType=1, format=44, extent=VkExtent3D(64, 64, 1),
        mipLevels=1, arrayLayers=1, samples=1, tiling=1,
        usage=0x17, sharingMode=0, initialLayout=0 if ext_img else 8,
    )
    img = ctypes.c_uint64()
    ri_c = vk.vkCreateImage(dev, ctypes.byref(ici_img), None, ctypes.byref(img))
    ri_b = vk.vkBindImageMemory(dev, img, mem, 0) if ri_c == 0 else -999
    img_ok = False
    got_img = None
    if ri_b == 0:
        ctypes.memset(dst_ptr.value, 0, 64)
        bi = VkCommandBufferBeginInfo(sType=42, flags=1)
        vk.vkBeginCommandBuffer(cb, ctypes.byref(bi))
        bar = VkImageMemoryBarrier(
            sType=45, srcAccessMask=0x4000, dstAccessMask=0x800,
            oldLayout=0 if ext_img else 8, newLayout=6,
            srcQueueFamilyIndex=0xFFFFFFFF, dstQueueFamilyIndex=0xFFFFFFFF,
            image=img, subresourceRange=VkImageSubresourceRange(1, 0, 1, 0, 1),
        )
        vk.vkCmdPipelineBarrier(cb, 0x4000, 0x1000, 0, 0, None, 0, None, 1, ctypes.byref(bar))
        reg = VkBufferImageCopy(
            bufferOffset=0, bufferRowLength=0, bufferImageHeight=0,
            imageSubresource=VkImageSubresourceLayers(1, 0, 0, 1),
            imageOffset=VkOffset3D(0, 0, 0), imageExtent=VkExtent3D(4, 1, 1),
        )
        vk.vkCmdCopyImageToBuffer(cb, img, 6, dst_buf, 1, ctypes.byref(reg))
        vk.vkEndCommandBuffer(cb)
        si = VkSubmitInfo(sType=4, commandBufferCount=1, pCommandBuffers=ctypes.pointer(cb))
        if vk.vkQueueSubmit(queue, 1, ctypes.byref(si), ctypes.c_uint64(0)) == 0 and vk.vkQueueWaitIdle(queue) == 0:
            got_img = struct.unpack("<IIII", ctypes.string_at(dst_ptr.value, 16))
            img_ok = (got_img == pat)
    if ri_c == 0:
        vk.vkDestroyImage(dev, img, None)
    if rb_c == 0:
        vk.vkDestroyBuffer(dev, buf, None)
    if rm == 0:
        vk.vkUnmapMemory(dev, mem)
    vk.vkFreeMemory(dev, mem, None)
    print(f"mt={mt}(flush={do_flush},extImg={ext_img}): same_ptr={same} buf_bind={rb_b} buf_ok={buf_ok} img_create={ri_c} img_bind={ri_b} img_ok={img_ok} got={[hex(x) for x in got_img] if got_img else None}")
