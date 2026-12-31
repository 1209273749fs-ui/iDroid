// SPDX-License-Identifier: GPL-3.0-or-later
// Whether the GPU can draw iOS's screen straight into a buffer that Android's display takes.
//
// iOS's compositor draws a BGRA surface, and gpu-host copies each into an RGBA hardware buffer to
// show it. For the surface itself to be shown, a hardware buffer has to exist in the surface's own
// format, be one the display can scan out, and be as fast to draw into as an image of the
// driver's own. This asks for each and prints the answers, a line a case. It shows nothing and
// changes nothing.
//   build.sh OUTDIR; push scanout-probe to /data/local/tmp and run it
#include <stdint.h>
#ifdef __ANDROID__  // built without the NDK's headers (build.sh)
typedef __SIZE_TYPE__ size_t;
int printf(const char*, ...);
int fflush(void*);
void* dlopen(const char*, int);
void* dlsym(void*, const char*);
#define RTLD_NOW 2
#else
#include <dlfcn.h>
#include <stdio.h>
#endif
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
typedef struct AHardwareBuffer AHardwareBuffer;
#ifdef __ANDROID__
#include <vulkan/vulkan_android.h>
#endif

typedef struct {
  uint32_t width, height, layers, format;
  uint64_t usage;
  uint32_t stride, rfu0;
  uint64_t rfu1;
} Desc;  // AHardwareBuffer_Desc

#define GLOBAL(X) X(vkCreateInstance)
#define INSTANCE(X)                                                                             \
  X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) X(vkGetPhysicalDeviceQueueFamilyProperties) \
  X(vkGetPhysicalDeviceMemoryProperties) X(vkGetPhysicalDeviceImageFormatProperties2) X(vkCreateDevice) X(vkGetDeviceProcAddr) \
  X(vkEnumerateDeviceExtensionProperties)
#define DEVICE(X)                                                                               \
  X(vkGetDeviceQueue) X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkAllocateMemory) X(vkFreeMemory) \
  X(vkBindImageMemory) X(vkCreateImageView) X(vkDestroyImageView) X(vkCreateRenderPass) X(vkDestroyRenderPass) X(vkCreateFramebuffer) \
  X(vkDestroyFramebuffer) X(vkCreateCommandPool) X(vkAllocateCommandBuffers) X(vkResetCommandPool) X(vkBeginCommandBuffer) \
  X(vkEndCommandBuffer) X(vkCmdBeginRenderPass) X(vkCmdEndRenderPass) X(vkCmdClearAttachments) X(vkCreateQueryPool)       \
  X(vkCmdResetQueryPool) X(vkCmdWriteTimestamp) X(vkGetQueryPoolResults) X(vkQueueSubmit) X(vkQueueWaitIdle)
#define DECLARE(n) static PFN_##n n;
GLOBAL(DECLARE) INSTANCE(DECLARE) DEVICE(DECLARE)

static VkInstance instance;
static VkPhysicalDevice gpu;
static VkDevice device;
static VkQueue queue;
static VkCommandPool pool;
static VkCommandBuffer cb;
static VkQueryPool queries;
static float period;
static VkPhysicalDeviceMemoryProperties memory;

#ifdef __ANDROID__
static int (*ahb_allocate)(const Desc*, AHardwareBuffer**);
static void (*ahb_release)(AHardwareBuffer*);
static void (*ahb_describe)(const AHardwareBuffer*, Desc*);
#endif

static VkRenderPass make_pass(VkFormat format, VkAttachmentLoadOp load) {
  VkAttachmentDescription a = {.format = format, .samples = VK_SAMPLE_COUNT_1_BIT, .loadOp = load,
                               .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                               .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                               .initialLayout = load == VK_ATTACHMENT_LOAD_OP_LOAD ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED,
                               .finalLayout = VK_IMAGE_LAYOUT_GENERAL};
  VkAttachmentReference ref = {0, VK_IMAGE_LAYOUT_GENERAL};
  VkSubpassDescription sub = {.colorAttachmentCount = 1, .pColorAttachments = &ref};
  VkRenderPassCreateInfo info = {VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 1, .pAttachments = &a, .subpassCount = 1, .pSubpasses = &sub};
  VkRenderPass pass = 0;
  vkCreateRenderPass(device, &info, 0, &pass);
  return pass;
}

// The middle of nine passes over the whole image, in microseconds: each loads as `load` says, clears
// a half of the picture to another color, so that no tile stays what it was, and stores.
static double time_pass(VkImageView view, VkFormat format, uint32_t w, uint32_t h, VkAttachmentLoadOp load) {
  VkRenderPass pass = make_pass(format, load);
  VkFramebufferCreateInfo fi = {VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = pass, .attachmentCount = 1, .pAttachments = &view, .width = w, .height = h, .layers = 1};
  VkFramebuffer fb = 0;
  if (!pass || vkCreateFramebuffer(device, &fi, 0, &fb)) return -1;
  double took[9];
  for (int i = 0; i < 9; ++i) {
    vkResetCommandPool(device, pool, 0);
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkBeginCommandBuffer(cb, &bi);
    vkCmdResetQueryPool(cb, queries, 0, 2);
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, queries, 0);
    VkClearValue clear = {.color.float32 = {.1f * (float)i, .5f, .3f, 1}};
    VkRenderPassBeginInfo ri = {VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = pass, .framebuffer = fb, .renderArea = {{0, 0}, {w, h}}, .clearValueCount = 1, .pClearValues = &clear};
    vkCmdBeginRenderPass(cb, &ri, VK_SUBPASS_CONTENTS_INLINE);
    VkClearAttachment ca = {VK_IMAGE_ASPECT_COLOR_BIT, 0, {.color.float32 = {.9f, .1f * (float)i, .2f, 1}}};
    VkClearRect rect = {{{0, 0}, {w / 2, h}}, 0, 1};
    vkCmdClearAttachments(cb, 1, &ca, 1, &rect);
    vkCmdEndRenderPass(cb);
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, queries, 1);
    vkEndCommandBuffer(cb);
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb};
    if (vkQueueSubmit(queue, 1, &si, 0) || vkQueueWaitIdle(queue)) return -2;
    uint64_t t[2] = {0, 0};
    vkGetQueryPoolResults(device, queries, 0, 2, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
    double us = (double)(t[1] - t[0]) * (double)period / 1000;
    int j = i;
    for (; j > 0 && took[j - 1] > us; --j) took[j] = took[j - 1];
    took[j] = us;
  }
  vkDestroyFramebuffer(device, fb, 0);
  vkDestroyRenderPass(device, pass, 0);
  return took[4];
}

static int memory_type(uint32_t bits) {
  for (uint32_t i = 0; i < memory.memoryTypeCount; ++i)
    if ((bits >> i & 1) && (memory.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) return (int)i;
  for (uint32_t i = 0; i < 32; ++i)
    if (bits >> i & 1) return (int)i;
  return -1;
}

// What a surface of iOS's is used as: drawn on, read back as it is drawn on, sampled, copied.
static const VkImageUsageFlags kUse = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT |
                                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

// Draws on an image, the driver's own (`buffer` null) or one over a hardware buffer.
static void draw(const char* name, VkFormat format, uint32_t w, uint32_t h, AHardwareBuffer* buffer, int mutable_format) {
  VkFormat views[2] = {format, format == VK_FORMAT_B8G8R8A8_UNORM ? VK_FORMAT_B8G8R8A8_SRGB : VK_FORMAT_R8G8B8A8_SRGB};
  VkImageFormatListCreateInfo list = {VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO, .viewFormatCount = 2, .pViewFormats = views};
  VkExternalMemoryImageCreateInfo ext = {VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, .pNext = mutable_format ? &list : 0, .handleTypes = 0x400};
  VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .pNext = buffer ? (void*)&ext : mutable_format ? (void*)&list : 0,
                          .flags = mutable_format ? VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT : 0, .imageType = VK_IMAGE_TYPE_2D, .format = format,
                          .extent = {w, h, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL,
                          .usage = kUse, .sharingMode = VK_SHARING_MODE_EXCLUSIVE, .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED};
  VkImage image = 0;
  VkResult r = vkCreateImage(device, &ii, 0, &image);
  if (r) {
    printf("  %s: no image (%d)\n", name, r);
    return;
  }
  VkDeviceMemory mem = 0;
  uint64_t size = 0;
#ifdef __ANDROID__
  VkImportAndroidHardwareBufferInfoANDROID import = {VK_STRUCTURE_TYPE_IMPORT_ANDROID_HARDWARE_BUFFER_INFO_ANDROID, .buffer = buffer};
  if (buffer) {
    PFN_vkGetAndroidHardwareBufferPropertiesANDROID properties =
        (PFN_vkGetAndroidHardwareBufferPropertiesANDROID)vkGetDeviceProcAddr(device, "vkGetAndroidHardwareBufferPropertiesANDROID");
    VkAndroidHardwareBufferPropertiesANDROID p = {VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_PROPERTIES_ANDROID};
    r = properties(device, buffer, &p);
    size = p.allocationSize;
    VkMemoryDedicatedAllocateInfo own = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, .pNext = &import, .image = image};
    VkMemoryAllocateInfo mi = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .pNext = &own, .allocationSize = size, .memoryTypeIndex = (uint32_t)memory_type(p.memoryTypeBits)};
    if (!r) r = vkAllocateMemory(device, &mi, 0, &mem);
  } else
#endif
  {
    VkMemoryRequirements need;
    vkGetImageMemoryRequirements(device, image, &need);
    size = need.size;
    VkMemoryDedicatedAllocateInfo own = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, .image = image};
    VkMemoryAllocateInfo mi = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .pNext = &own, .allocationSize = size, .memoryTypeIndex = (uint32_t)memory_type(need.memoryTypeBits)};
    r = vkAllocateMemory(device, &mi, 0, &mem);
  }
  if (!r) r = vkBindImageMemory(device, image, mem, 0);
  VkImageView view = 0;
  VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = image, .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = format, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
  if (!r) r = vkCreateImageView(device, &vi, 0, &view);
  if (r) {
    printf("  %s: cannot be drawn on (%d)\n", name, r);
  } else {
    double cleared = time_pass(view, format, w, h, VK_ATTACHMENT_LOAD_OP_CLEAR);
    double loaded = time_pass(view, format, w, h, VK_ATTACHMENT_LOAD_OP_LOAD);
    printf("  %s: %llu KiB, clear+store %.0f us, load+store %.0f us\n", name, (unsigned long long)(size / 1024), cleared, loaded);
  }
  if (view) vkDestroyImageView(device, view, 0);
  vkDestroyImage(device, image, 0);
  if (mem) vkFreeMemory(device, mem, 0);
}

#ifdef __ANDROID__
static void ask(const char* name, uint32_t ahb_format, uint64_t usage, VkFormat want, uint32_t w, uint32_t h) {
  Desc d = {w, h, 1, ahb_format, usage, 0, 0, 0};
  AHardwareBuffer* b = 0;
  int e = ahb_allocate(&d, &b);
  if (e || !b) {
    printf("%s usage %#llx: gralloc gives none (%d)\n", name, (unsigned long long)usage, e);
    return;
  }
  ahb_describe(b, &d);
  VkAndroidHardwareBufferFormatPropertiesANDROID f = {VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_FORMAT_PROPERTIES_ANDROID};
  VkAndroidHardwareBufferPropertiesANDROID p = {VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_PROPERTIES_ANDROID, .pNext = &f};
  PFN_vkGetAndroidHardwareBufferPropertiesANDROID properties =
      (PFN_vkGetAndroidHardwareBufferPropertiesANDROID)vkGetDeviceProcAddr(device, "vkGetAndroidHardwareBufferPropertiesANDROID");
  VkResult r = properties(device, b, &p);
  printf("%s usage %#llx: stride %u, vulkan %d, format %d (wanted %d), external %#llx, features %#x\n", name, (unsigned long long)usage, d.stride,
         r, f.format, want, (unsigned long long)f.externalFormat, f.formatFeatures);
  if (!r && f.format == want) {
    draw("plain", want, w, h, b, 0);
    draw("with sRGB views", want, w, h, b, 1);
  }
  ahb_release(b);
}
#endif

int main(void) {
  void* lib = dlopen("libvulkan.so", RTLD_NOW);
  if (!lib) lib = dlopen("libvulkan.so.1", RTLD_NOW);
  if (!lib) return printf("no Vulkan\n"), 1;
  PFN_vkGetInstanceProcAddr get = (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr");
#define LOAD(n) n = (PFN_##n)get(instance, #n);
  GLOBAL(LOAD)
  VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_2};
  VkInstanceCreateInfo ic = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
  if (vkCreateInstance(&ic, 0, &instance)) return printf("no instance\n"), 1;
  INSTANCE(LOAD)
  uint32_t n = 1;
  vkEnumeratePhysicalDevices(instance, &n, &gpu);
  if (!gpu) return printf("no GPU\n"), 1;
  VkPhysicalDeviceProperties props;
  vkGetPhysicalDeviceProperties(gpu, &props);
  vkGetPhysicalDeviceMemoryProperties(gpu, &memory);
  period = props.limits.timestampPeriod;
  printf("%s, driver %#x\n", props.deviceName, props.driverVersion);
  float priority = 1;
  VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &priority};
  const char* names[] = {"VK_ANDROID_external_memory_android_hardware_buffer", "VK_EXT_queue_family_foreign"};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi};
#ifdef __ANDROID__
  di.enabledExtensionCount = 2, di.ppEnabledExtensionNames = names;
#else
  (void)names;
#endif
  VkResult r = vkCreateDevice(gpu, &di, 0, &device);
  if (r) return printf("no device (%d)\n", r), 1;
  DEVICE(LOAD)
  vkGetDeviceQueue(device, 0, 0, &queue);
  VkCommandPoolCreateInfo ci = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  vkCreateCommandPool(device, &ci, 0, &pool);
  VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = pool, .commandBufferCount = 1};
  vkAllocateCommandBuffers(device, &ai, &cb);
  VkQueryPoolCreateInfo qp = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = 2};
  vkCreateQueryPool(device, &qp, 0, &queries);

  static const uint32_t screens[2][2] = {{2007, 2853}, {1398, 2034}};  // the inner screen, the outer
  for (int round = 0; round < 2; ++round)  // the first also wakes the clocks up: take the second's times
    for (int s = 0; s < 2; ++s) {
      const uint32_t w = screens[s][0], h = screens[s][1];
      printf("== round %d, %ux%u\n", round + 1, w, h);
      printf("the driver's own, as the surfaces are now\n");
      draw("BGRA", VK_FORMAT_B8G8R8A8_UNORM, w, h, 0, 0);
      draw("BGRA with sRGB views", VK_FORMAT_B8G8R8A8_UNORM, w, h, 0, 1);
#ifdef __ANDROID__
      void* nw = dlopen("libnativewindow.so", RTLD_NOW);
      if (!nw) return printf("no libnativewindow\n"), 1;
      ahb_allocate = (int (*)(const Desc*, AHardwareBuffer**))dlsym(nw, "AHardwareBuffer_allocate");
      ahb_release = (void (*)(AHardwareBuffer*))dlsym(nw, "AHardwareBuffer_release");
      ahb_describe = (void (*)(const AHardwareBuffer*, Desc*))dlsym(nw, "AHardwareBuffer_describe");
      // Sampled and drawn on, and with that shown by the display's own planes.
      const uint64_t use = 0x300, shown = 0xB00;
      ask("RGBA (1)", 1, shown, VK_FORMAT_R8G8B8A8_UNORM, w, h);
      ask("BGRA (5)", 5, use, VK_FORMAT_B8G8R8A8_UNORM, w, h);
      ask("BGRA (5)", 5, shown, VK_FORMAT_B8G8R8A8_UNORM, w, h);
#endif
    }
  fflush(0);
  return 0;
}
