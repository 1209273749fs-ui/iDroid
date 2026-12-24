#!/usr/bin/env python3
"""Read-only Mali-G2-Ultra-NX Vulkan import & attachment-loop diagnostic probe."""
import ctypes
import mmap
import os
import sys

# Load system Vulkan loader directly (bypasses Termux lavapipe)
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

class VkExtensionProperties(ctypes.Structure):
    _fields_ = [("extensionName", ctypes.c_char * 256), ("specVersion", ctypes.c_uint32)]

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

class VkPhysicalDeviceExternalBufferInfo(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("flags", ctypes.c_uint32),
        ("usage", ctypes.c_uint32), ("handleType", ctypes.c_uint32),
    ]

class VkExternalMemoryProperties(ctypes.Structure):
    _fields_ = [
        ("externalMemoryFeatures", ctypes.c_uint32),
        ("exportFromImportedHandleTypes", ctypes.c_uint32),
        ("compatibleHandleTypes", ctypes.c_uint32),
    ]

class VkExternalBufferProperties(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("externalMemoryProperties", VkExternalMemoryProperties)]

class VkPhysicalDeviceExternalMemoryHostPropertiesEXT(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("minImportedHostPointerAlignment", ctypes.c_uint64)]

class VkPhysicalDeviceProperties2(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("pad", ctypes.c_byte * 1024)]

class VkMemoryHostPointerPropertiesEXT(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("memoryTypeBits", ctypes.c_uint32)]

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

class VkPhysicalDeviceFeatures2(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("pad", ctypes.c_byte * 256)]

class VkBoolFeature1(ctypes.Structure):
    _fields_ = [("sType", ctypes.c_int), ("pNext", ctypes.c_void_p), ("f1", ctypes.c_uint32), ("f2", ctypes.c_uint32), ("f3", ctypes.c_uint32)]

app = VkApplicationInfo(sType=0, apiVersion=(1 << 22) | (3 << 12))
ici = VkInstanceCreateInfo(sType=1, pApplicationInfo=ctypes.byref(app))
inst = ctypes.c_void_p()
assert vk.vkCreateInstance(ctypes.byref(ici), None, ctypes.byref(inst)) == 0

cnt = ctypes.c_uint32(1)
pdev = ctypes.c_void_p()
vk.vkEnumeratePhysicalDevices(inst, ctypes.byref(cnt), ctypes.byref(pdev))

ec = ctypes.c_uint32(0)
vk.vkEnumerateDeviceExtensionProperties(pdev, None, ctypes.byref(ec), None)
exts = (VkExtensionProperties * ec.value)()
vk.vkEnumerateDeviceExtensionProperties(pdev, None, ctypes.byref(ec), exts)
ext_names = {e.extensionName.decode() for e in exts}
watch = [
    "VK_EXT_external_memory_host",
    "VK_EXT_external_memory_dma_buf",
    "VK_KHR_external_memory_fd",
    "VK_EXT_attachment_feedback_loop_layout",
    "VK_EXT_attachment_feedback_loop_dynamic_state",
    "VK_KHR_dynamic_rendering_local_read",
    "VK_EXT_shader_tile_image",
    "VK_EXT_rasterization_order_attachment_access",
    "VK_KHR_unified_image_layouts",
    "VK_EXT_graphics_pipeline_library",
]
print("EXTS:", {k: (k in ext_names) for k in watch})

# Query host pointer alignment
hp = VkPhysicalDeviceExternalMemoryHostPropertiesEXT(sType=1000178002)
p2 = VkPhysicalDeviceProperties2(sType=1000059001, pNext=ctypes.cast(ctypes.byref(hp), ctypes.c_void_p))
vk.vkGetPhysicalDeviceProperties2(pdev, ctypes.byref(p2))
print("minImportedHostPointerAlignment:", hp.minImportedHostPointerAlignment)

# Query external buffer properties for HOST_ALLOCATION_BIT_EXT (0x80) with BUFFER_USAGE
for label, usage in [("all_0x201ff", 0x201ff), ("basic_0x1ff", 0x1ff), ("storage_bda_0x20023", 0x20023), ("xfer_0x3", 0x3)]:
    bi = VkPhysicalDeviceExternalBufferInfo(sType=1000071002, usage=usage, handleType=0x80)
    bp = VkExternalBufferProperties(sType=1000071003)
    vk.vkGetPhysicalDeviceExternalBufferProperties(pdev, ctypes.byref(bi), ctypes.byref(bp))
    em = bp.externalMemoryProperties
    print(f"extBuf[{label}]: feat=0x{em.externalMemoryFeatures:x} expFrom=0x{em.exportFromImportedHandleTypes:x} compat=0x{em.compatibleHandleTypes:x}")

# Query key features (feedback loop, local read, tile image, raster order)
for name, stype in [
    ("feedback_loop_layout", 1000339000),
    ("feedback_loop_dyn", 1000524000),
    ("local_read", 1000232000),
    ("tile_image", 1000395000),
    ("raster_order", 1000342000),
]:
    fb = VkBoolFeature1(sType=stype)
    f2 = VkPhysicalDeviceFeatures2(sType=1000059000, pNext=ctypes.cast(ctypes.byref(fb), ctypes.c_void_p))
    vk.vkGetPhysicalDeviceFeatures2(pdev, ctypes.byref(f2))
    print(f"feat[{name}]: {fb.f1}, {fb.f2}, {fb.f3}")

# Create device with VK_EXT_external_memory_host
prio = ctypes.c_float(1.0)
qci = VkDeviceQueueCreateInfo(sType=2, queueFamilyIndex=0, queueCount=1, pQueuePriorities=ctypes.byref(prio))
en = (ctypes.c_char_p * 1)(b"VK_EXT_external_memory_host")
dci = VkDeviceCreateInfo(sType=3, queueCreateInfoCount=1, pQueueCreateInfos=ctypes.byref(qci), enabledExtensionCount=1, ppEnabledExtensionNames=en)
dev = ctypes.c_void_p()
res = vk.vkCreateDevice(pdev, ctypes.byref(dci), None, ctypes.byref(dev))
print("vkCreateDevice:", res)
if res != 0:
    sys.exit(0)

get_proc = vk.vkGetDeviceProcAddr
get_proc.restype = ctypes.c_void_p
get_proc.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
fn_ptr = get_proc(dev, b"vkGetMemoryHostPointerPropertiesEXT")
get_hp_props = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_uint32, ctypes.c_void_p, ctypes.POINTER(VkMemoryHostPointerPropertiesEXT))(fn_ptr)

# Buffer requirements for external HOST_ALLOCATION buffer (0x201ff = BDA + all)
for label, usage in [("all_0x201ff", 0x201ff), ("no_bda_0x1ff", 0x1ff)]:
    emb = VkExternalMemoryBufferCreateInfo(sType=1000072000, handleTypes=0x80)
    bci = VkBufferCreateInfo(sType=12, pNext=ctypes.cast(ctypes.byref(emb), ctypes.c_void_p), size=65536, usage=usage)
    buf = ctypes.c_uint64()
    r = vk.vkCreateBuffer(dev, ctypes.byref(bci), None, ctypes.byref(buf))
    req = VkMemoryRequirements()
    if r == 0:
        vk.vkGetBufferMemoryRequirements(dev, buf, ctypes.byref(req))
        vk.vkDestroyBuffer(dev, buf, None)
    print(f"extBufReq[{label}]: r={r} sz={req.size} al={req.alignment} bits=0x{req.memoryTypeBits:x}")

# Test mmap anonymous + memfd shared
libc = ctypes.CDLL(None)
libc.mmap.restype = ctypes.c_void_p
libc.mmap.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_long]

def test_ptr(kind, ptr, size=65536):
    props = VkMemoryHostPointerPropertiesEXT(sType=1000178001)
    r = get_hp_props(dev, 0x80, ctypes.c_void_p(ptr), ctypes.byref(props))
    print(f"hostPtr[{kind}]: ptr=0x{ptr:x} r={r} offered=0x{props.memoryTypeBits:x}")
    if r != 0:
        return
    for mt in range(32):
        if not (props.memoryTypeBits & (1 << mt)):
            continue
        imp = VkImportMemoryHostPointerInfoEXT(sType=1000178000, handleType=0x80, pHostPointer=ctypes.c_void_p(ptr))
        fl = VkMemoryAllocateFlagsInfo(sType=1000060000, pNext=ctypes.cast(ctypes.byref(imp), ctypes.c_void_p), flags=0x2)  # BDA
        ai = VkMemoryAllocateInfo(sType=5, pNext=ctypes.cast(ctypes.byref(fl), ctypes.c_void_p), allocationSize=size, memoryTypeIndex=mt)
        mem = ctypes.c_uint64()
        ra = vk.vkAllocateMemory(dev, ctypes.byref(ai), None, ctypes.byref(mem))
        mp = ctypes.c_void_p()
        rm = -999
        if ra == 0:
            rm = vk.vkMapMemory(dev, mem, ctypes.c_uint64(0), ctypes.c_uint64(size), 0, ctypes.byref(mp))
            same = (mp.value == ptr) if rm == 0 else False
            if rm == 0:
                vk.vkUnmapMemory(dev, mem)
            vk.vkFreeMemory(dev, mem, None)
            print(f"  mt={mt}: alloc={ra} map={rm} mapped=0x{mp.value or 0:x} same_ptr={same}")
        else:
            print(f"  mt={mt}: alloc={ra}")

p_priv = libc.mmap(None, 65536, 3, 0x22, -1, 0)  # MAP_PRIVATE | MAP_ANONYMOUS
test_ptr("anon_private", p_priv)

fd = os.memfd_create("m2v_probe")
os.ftruncate(fd, 65536)
p_sh = libc.mmap(None, 65536, 3, 0x01, fd, 0)  # MAP_SHARED
test_ptr("memfd_shared", p_sh)
os.close(fd)
