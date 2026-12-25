#!/usr/bin/env python3
"""Read-only Mali-G2-Ultra-NX probe: tests buffer usage memoryTypeBits, vkBindBufferMemory,
vkGetBufferDeviceAddress, and real GPU vkCmdCopyBuffer from imported host memory."""
import ctypes
import os
import struct
import sys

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


class VkMemoryAllocateFlagsInfo(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("flags", ctypes.c_uint32), ("deviceMask", ctypes.c_uint32)]


class VkMemoryAllocateInfo(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("allocationSize", ctypes.c_uint64), ("memoryTypeIndex", ctypes.c_uint32)]


class VkBufferDeviceAddressInfo(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("buffer", ctypes.c_uint64)]


class VkMappedMemoryRange(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_int), ("pNext", ctypes.c_void_p),
        ("memory", ctypes.c_uint64), ("offset", ctypes.c_uint64), ("size", ctypes.c_uint64),
    ]


class VkCommandPoolCreateInfo(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("flags", ctypes.c_uint32), ("queueFamilyIndex", ctypes.c_uint32)]


class VkCommandBufferAllocateInfo(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_int), ("pNext", ctypes.c_void_p),
        ("commandPool", ctypes.c_uint64), ("level", ctypes.c_int), ("commandBufferCount", ctypes.c_uint32),
    ]


class VkCommandBufferBeginInfo(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("flags", ctypes.c_uint32), ("pInheritanceInfo", ctypes.c_void_p)]


class VkBufferCopy(ctypes.Structure):
    _fields_ = [("srcOffset", ctypes.c_uint64), ("dstOffset", ctypes.c_uint64), ("size", ctypes.c_uint64)]


class VkSubmitInfo(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_int), ("pNext", ctypes.c_void_p),
        ("waitSemaphoreCount", ctypes.c_uint32), ("pWaitSemaphores", ctypes.c_void_p), ("pWaitDstStageMask", ctypes.c_void_p),
        ("commandBufferCount", ctypes.c_uint32), ("pCommandBuffers", ctypes.POINTER(ctypes.c_void_p)),
        ("signalSemaphoreCount", ctypes.c_uint32), ("pSignalSemaphores", ctypes.c_void_p),
    ]


# Explicit argtypes for 64-bit Vulkan handles on aarch64
vk.vkGetBufferDeviceAddress.restype = ctypes.c_uint64
vk.vkGetBufferDeviceAddress.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
vk.vkBindBufferMemory.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_uint64, ctypes.c_uint64]
vk.vkMapMemory.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_uint64, ctypes.c_uint64, ctypes.c_uint32, ctypes.c_void_p]
vk.vkUnmapMemory.argtypes = [ctypes.c_void_p, ctypes.c_uint64]
vk.vkFreeMemory.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_void_p]
vk.vkDestroyBuffer.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_void_p]
vk.vkGetBufferMemoryRequirements.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_void_p]
vk.vkCmdCopyBuffer.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_uint64, ctypes.c_uint32, ctypes.c_void_p]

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

# 1. Check memoryTypeBits per buffer usage (with & without external HOST_ALLOCATION)
for ext in (False, True):
    res_map = {}
    for name, usage in [
        ("xfer", 0x3), ("texel", 0xc), ("ubo", 0x10), ("ssbo", 0x20),
        ("idx_vtx", 0xc0), ("indir", 0x100), ("bda", 0x20000), ("all", 0x201ff),
    ]:
        emb = VkExternalMemoryBufferCreateInfo(sType=1000072000, handleTypes=0x80)
        bci = VkBufferCreateInfo(
            sType=12, pNext=ctypes.addressof(emb) if ext else 0,
            size=65536, usage=usage,
        )
        b = ctypes.c_uint64()
        r = vk.vkCreateBuffer(dev, ctypes.byref(bci), None, ctypes.byref(b))
        req = VkMemoryRequirements()
        if r == 0:
            vk.vkGetBufferMemoryRequirements(dev, b, ctypes.byref(req))
            vk.vkDestroyBuffer(dev, b, None)
        res_map[name] = hex(req.memoryTypeBits) if r == 0 else f"err={r}"
    print(f"bufBits[ext={ext}]:", res_map)

# 2. Prepare destination readback buffer on mt=8 (HOST_COHERENT)
dst_bci = VkBufferCreateInfo(sType=12, size=65536, usage=0x3)
dst_buf = ctypes.c_uint64()
assert vk.vkCreateBuffer(dev, ctypes.byref(dst_bci), None, ctypes.byref(dst_buf)) == 0
dst_ai = VkMemoryAllocateInfo(sType=5, allocationSize=65536, memoryTypeIndex=8)
dst_mem = ctypes.c_uint64()
assert vk.vkAllocateMemory(dev, ctypes.byref(dst_ai), None, ctypes.byref(dst_mem)) == 0
assert vk.vkBindBufferMemory(dev, dst_buf, dst_mem, 0) == 0
dst_ptr = ctypes.c_void_p()
assert vk.vkMapMemory(dev, dst_mem, 0, 65536, 0, ctypes.byref(dst_ptr)) == 0

# Command pool + command buffer
cpci = VkCommandPoolCreateInfo(sType=39, flags=0x2, queueFamilyIndex=0)
pool = ctypes.c_uint64()
assert vk.vkCreateCommandPool(dev, ctypes.byref(cpci), None, ctypes.byref(pool)) == 0
cbai = VkCommandBufferAllocateInfo(sType=40, commandPool=pool, level=0, commandBufferCount=1)
cb = ctypes.c_void_p()
assert vk.vkAllocateCommandBuffers(dev, ctypes.byref(cbai), ctypes.byref(cb)) == 0

libc = ctypes.CDLL(None)
libc.mmap.restype = ctypes.c_void_p
libc.mmap.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_long]

fd = os.memfd_create("m2v_bind_test")
os.ftruncate(fd, 65536)
src_ptr = libc.mmap(None, 65536, 3, 0x01, fd, 0)
ctypes.memmove(src_ptr, struct.pack("<IIII", 0xCAFEBABE, 0x12345678, 0xA5A5A5A5, 0xDEADBEEF), 16)

# 3. Test import on mt=1, mt=0, mt=8, mt=14: alloc + bind(0x201ff) + BDA + GPU vkCmdCopyBuffer readback!
for mt in (1, 0, 8, 14):
    imp = VkImportMemoryHostPointerInfoEXT(sType=1000178000, handleType=0x80, pHostPointer=ctypes.c_void_p(src_ptr))
    fl = VkMemoryAllocateFlagsInfo(sType=1000060000, pNext=ctypes.addressof(imp), flags=0x2)
    ai = VkMemoryAllocateInfo(sType=5, pNext=ctypes.addressof(fl), allocationSize=65536, memoryTypeIndex=mt)
    mem = ctypes.c_uint64()
    ra = vk.vkAllocateMemory(dev, ctypes.byref(ai), None, ctypes.byref(mem))
    if ra != 0:
        print(f"test[mt={mt}]: alloc={ra}")
        continue
    emb = VkExternalMemoryBufferCreateInfo(sType=1000072000, handleTypes=0x80)
    bci = VkBufferCreateInfo(sType=12, pNext=ctypes.addressof(emb), size=65536, usage=0x201ff)
    buf = ctypes.c_uint64()
    rc = vk.vkCreateBuffer(dev, ctypes.byref(bci), None, ctypes.byref(buf))
    rb = vk.vkBindBufferMemory(dev, buf, mem, 0) if rc == 0 else -999
    bda_val = 0
    gpu_words = None
    if rb == 0:
        bdai = VkBufferDeviceAddressInfo(sType=1000244001, buffer=buf)
        bda_val = vk.vkGetBufferDeviceAddress(dev, ctypes.byref(bdai))
        # Flush src if non-coherent (mt=1 or mt=14)
        mp = ctypes.c_void_p()
        rm = vk.vkMapMemory(dev, mem, 0, 65536, 0, ctypes.byref(mp))
        if rm == 0:
            mr = VkMappedMemoryRange(sType=6, memory=mem, offset=0, size=65536)
            vk.vkFlushMappedMemoryRanges(dev, 1, ctypes.byref(mr))
        # Clear dst
        ctypes.memset(dst_ptr.value, 0, 64)
        bi = VkCommandBufferBeginInfo(sType=42, flags=1)
        vk.vkBeginCommandBuffer(cb, ctypes.byref(bi))
        region = VkBufferCopy(srcOffset=0, dstOffset=0, size=64)
        vk.vkCmdCopyBuffer(cb, buf, dst_buf, 1, ctypes.byref(region))
        vk.vkEndCommandBuffer(cb)
        si = VkSubmitInfo(sType=4, commandBufferCount=1, pCommandBuffers=ctypes.pointer(cb))
        rs = vk.vkQueueSubmit(queue, 1, ctypes.byref(si), ctypes.c_uint64(0))
        rw = vk.vkQueueWaitIdle(queue)
        raw = ctypes.string_at(dst_ptr.value, 16)
        gpu_words = [hex(x) for x in struct.unpack("<IIII", raw)]
        if rm == 0:
            vk.vkUnmapMemory(dev, mem)
    else:
        rs = rw = -999
    if rc == 0:
        vk.vkDestroyBuffer(dev, buf, None)
    vk.vkFreeMemory(dev, mem, None)
    print(f"test[mt={mt}]: alloc={ra} create={rc} bind={rb} bda=0x{bda_val:x} submit={rs} wait={rw} gpu_read={gpu_words}")

os.close(fd)
