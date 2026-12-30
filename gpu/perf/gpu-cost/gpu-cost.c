// SPDX-License-Identifier: GPL-3.0-or-later
// What each part of a compositor's drawing costs on this GPU, by its driver: where a fragment
// shader reads its constants from, the memory a target is made in, and a render pass itself. Draws
// off screen at the Duo's inner size, needs no window and writes nothing. Each case runs beside the
// others in several rounds, so a clock that moves meets them alike; the median is printed.
#include <stddef.h>
#include <stdint.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#include "shaders.h"
int printf(const char*, ...);
int fflush(void*);
int strcmp(const char*, const char*);
void* memcpy(void*, const void*, size_t);
void* memset(void*, int, size_t);
void _exit(int);
void* dlopen(const char*, int);
void* dlsym(void*, const char*);

enum { W = 2007, H = 2853, ROUNDS = 7, LAYERS = 8 };
#define FUNCS(X)                                                                                   \
  X(EnumeratePhysicalDevices) X(GetPhysicalDeviceProperties) X(GetPhysicalDeviceFeatures2)         \
  X(GetPhysicalDeviceMemoryProperties) X(GetPhysicalDeviceQueueFamilyProperties) X(CreateDevice)   \
  X(EnumerateDeviceExtensionProperties) X(GetDeviceQueue) X(CreateCommandPool)                     \
  X(AllocateCommandBuffers) X(BeginCommandBuffer) X(EndCommandBuffer) X(CreateQueryPool)           \
  X(CmdResetQueryPool) X(CmdWriteTimestamp2) X(GetQueryPoolResults) X(QueueSubmit)                 \
  X(QueueWaitIdle) X(CreateImage) X(GetImageMemoryRequirements) X(AllocateMemory)                  \
  X(BindImageMemory) X(CreateImageView) X(CreateBuffer) X(GetBufferMemoryRequirements)             \
  X(BindBufferMemory) X(MapMemory) X(GetBufferDeviceAddress) X(CreateSampler)                      \
  X(CreateDescriptorSetLayout) X(CreatePipelineLayout) X(CreateDescriptorPool)                     \
  X(AllocateDescriptorSets) X(UpdateDescriptorSets) X(CreateShaderModule)                          \
  X(CreateGraphicsPipelines) X(CmdBeginRendering) X(CmdEndRendering) X(CmdBindPipeline)            \
  X(CmdBindDescriptorSets) X(CmdPushConstants) X(CmdSetViewport) X(CmdSetScissor) X(CmdDraw)       \
  X(CmdPipelineBarrier2) X(GetPhysicalDeviceProperties2) X(CreateRenderPass) X(CreateFramebuffer)   \
  X(CmdBeginRenderPass) X(CmdEndRenderPass)
#define X(n) static PFN_vk##n n;
FUNCS(X)
#undef X

static VkPhysicalDevice phys;
static VkDevice dev;
static VkPhysicalDeviceMemoryProperties mem;
static VkBool32 controls, orders, loops;
static PFN_vkGetImageSubresourceLayout2EXT layout_of;

static void check(VkResult r, const char* what) {
  if (r == VK_SUCCESS) return;
  printf("FAILED %s: %d\n", what, r);
  fflush(NULL);
  _exit(1);
}
static VkDeviceMemory memory(VkMemoryRequirements need, VkMemoryPropertyFlags want, int address) {
  uint32_t type = 0;
  while (type < mem.memoryTypeCount && !((need.memoryTypeBits >> type & 1) &&
                                         (mem.memoryTypes[type].propertyFlags & want) == want))
    type++;
  VkMemoryAllocateFlagsInfo flags = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, 0,
                                     VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, 0};
  VkMemoryAllocateInfo info = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, address ? &flags : NULL,
                               need.size, type};
  VkDeviceMemory made;
  check(AllocateMemory(dev, &info, NULL, &made), "memory");
  return made;
}

typedef struct {
  VkImage image;
  VkImageView view;
} Image;
// What a target is made for: STORED is storage, mutable and extended use together, LISTED is mutable
// with its formats named, as the translator makes most of its own, INPUT and LOOP are read by the
// draws of the pass that renders to them.
enum { PLAIN, STORED, UNPACKED, STORAGE, MUTABLE, LISTED, INPUT, LOOP, KINDS };
static const char* const kinds[KINDS] = {"plain",   "storable", "uncompressed", "storage alone",
                                         "mutable", "mutable, formats listed", "input attachment",
                                         "input and feedback loop"};
static int offered(int kind) {
  return kind == UNPACKED ? (int)controls : kind == LOOP ? (int)loops : 1;
}
static Image image(VkFormat format, uint32_t w, uint32_t h, int kind) {
  VkImageCompressionControlEXT none = {VK_STRUCTURE_TYPE_IMAGE_COMPRESSION_CONTROL_EXT, 0,
                                       VK_IMAGE_COMPRESSION_DISABLED_EXT, 0, 0};
  VkImageCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  VkFormat both[2] = {VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_B8G8R8A8_SRGB};
  VkImageFormatListCreateInfo list = {VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO, 0, 2, both};
  info.pNext = kind == UNPACKED ? (void*)&none : kind == LISTED ? (void*)&list : NULL;
  info.imageType = VK_IMAGE_TYPE_2D;
  info.format = format;
  info.extent = (VkExtent3D){w, h, 1};
  info.mipLevels = info.arrayLayers = 1;
  info.samples = VK_SAMPLE_COUNT_1_BIT;
  info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
               VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  if (kind == STORED) {
    info.flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT | VK_IMAGE_CREATE_EXTENDED_USAGE_BIT;
    info.usage |= VK_IMAGE_USAGE_STORAGE_BIT;
  }
  VkImageUsageFlags read = 0;
  if (kind == STORAGE) info.usage |= VK_IMAGE_USAGE_STORAGE_BIT;
  if (kind == MUTABLE || kind == LISTED) info.flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
  if (kind == INPUT || kind == LOOP) read = VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT;
  if (kind == LOOP) read |= VK_IMAGE_USAGE_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT;
  info.usage |= read;
  Image made;
  check(CreateImage(dev, &info, NULL, &made.image), "image");
  VkMemoryRequirements need;
  GetImageMemoryRequirements(dev, made.image, &need);
  check(BindImageMemory(dev, made.image, memory(need, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0), 0),
        "image memory");
  VkImageViewUsageCreateInfo usage = {VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO, 0,
                                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                          VK_IMAGE_USAGE_SAMPLED_BIT | read};
  VkImageViewCreateInfo view = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, &usage, 0, made.image,
                                VK_IMAGE_VIEW_TYPE_2D, format};
  view.subresourceRange =
      (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  check(CreateImageView(dev, &view, NULL, &made.view), "view");
  return made;
}

enum { BGRA = VK_FORMAT_B8G8R8A8_UNORM, HALF = VK_FORMAT_R16G16B16A16_SFLOAT,
       TEN = VK_FORMAT_A2B10G10R10_UNORM_PACK32, ELEVEN = VK_FORMAT_B10G11R11_UFLOAT_PACK32 };
// The formats of the targets, the last two what might stand in for half floats.
enum { FORMATS = 4 };
static const VkFormat formats_of[FORMATS] = {BGRA, HALF, TEN, ELEVEN};
static const char* const format_names[FORMATS] = {"BGRA8", "RGBA16F", "RGB10A2", "RG11B10F"};
static int format_at(VkFormat f) {
  int at = 0;
  while (formats_of[at] != f) at++;
  return at;
}
enum { FULL, SMALL, NARROW };
enum { DYNAMIC, OBJECT, ORDERED, FETCHED };  // FETCHED blends in the shader, over what it reads
typedef struct {
  const char* name;
  const uint32_t* code;  // none: a pass without a draw
  size_t size;
  int passes, draws;
  VkFormat format;
  int kind;  // the target's
  int area;  // SMALL draws 64x64 of it, NARROW the same in a render area as small
  int over;  // the pass is a render pass object, its draws in raster order from ORDERED on
  int second;  // a half-float attachment no draw writes and nothing keeps
} Case;
#define S(n) n, sizeof(n)
static const Case cases[] = {
    {"plain layer", S(frag_text), 1, LAYERS, BGRA, PLAIN},
    {"16 constants, in the shader's text", S(frag_c0), 1, LAYERS, BGRA, PLAIN},
    {"16 constants, by address, translator's way", S(frag_c1), 1, LAYERS, BGRA, PLAIN},
    {"16 constants, by address, plain", S(frag_c2), 1, LAYERS, BGRA, PLAIN},
    {"16 constants, uniform buffer", S(frag_c3), 1, LAYERS, BGRA, PLAIN},
    {"16 constants, storage buffer", S(frag_c4), 1, LAYERS, BGRA, PLAIN},
    {"6 constants, by address, translator's way", S(frag_s1), 1, LAYERS, BGRA, PLAIN},
    {"6 constants, uniform buffer", S(frag_s3), 1, LAYERS, BGRA, PLAIN},
    {"6 constants, push constants", S(frag_s5), 1, LAYERS, BGRA, PLAIN},
    {"1 sample", S(frag_t1), 1, LAYERS, BGRA, PLAIN},
    {"16 samples", S(frag_t16), 1, 1, BGRA, PLAIN},
    {"1 pass of 8 layers, storable target", S(frag_text), 1, LAYERS, BGRA, STORED},
    {"1 pass of 8 layers, uncompressed target", S(frag_text), 1, LAYERS, BGRA, UNPACKED},
    {"8 passes, no draw", NULL, 0, 8, 0, BGRA, PLAIN},
    {"8 passes, 64x64 drawn", S(frag_text), 8, 1, BGRA, PLAIN, SMALL},
    {"8 passes, 64x64 drawn, area narrowed", S(frag_text), 8, 1, BGRA, PLAIN, NARROW},
    {"8 passes, a layer each", S(frag_text), 8, 1, BGRA, PLAIN},
    {"8 passes, a layer each, storable target", S(frag_text), 8, 1, BGRA, STORED},
    {"8 passes, a layer each, uncompressed target", S(frag_text), 8, 1, BGRA, UNPACKED},
    {"8 passes, a layer each, unused half-float", S(frag_text), 8, 1, BGRA, PLAIN, FULL, DYNAMIC, 1},
    {"8 passes, a layer each, half-float target", S(frag_text), 8, 1, HALF, PLAIN},
    {"8 passes, a layer each, storage alone", S(frag_text), 8, 1, BGRA, STORAGE},
    {"8 passes, a layer each, mutable", S(frag_text), 8, 1, BGRA, MUTABLE},
    {"8 passes, a layer each, mutable, listed", S(frag_text), 8, 1, BGRA, LISTED},
    {"8 passes, a layer each, input attachment", S(frag_text), 8, 1, BGRA, INPUT},
    {"8 passes, a layer each, input and loop", S(frag_text), 8, 1, BGRA, LOOP},
    {"8 passes, a layer each, half-float, uncompressed", S(frag_text), 8, 1, HALF, UNPACKED},
    {"8 passes, a layer each, 10-bit target", S(frag_text), 8, 1, TEN, PLAIN},
    {"8 passes, a layer each, 11-bit float target", S(frag_text), 8, 1, ELEVEN, PLAIN},
    {"1 pass of 8 layers, half-float target", S(frag_text), 1, LAYERS, HALF, PLAIN},
    {"1 pass of 8 layers, 10-bit target", S(frag_text), 1, LAYERS, TEN, PLAIN},
    {"1 pass of 8 layers, 11-bit float target", S(frag_text), 1, LAYERS, ELEVEN, PLAIN},
    {"8 layers, render pass object", S(frag_text), 1, LAYERS, BGRA, INPUT, FULL, OBJECT},
    {"8 layers, raster order", S(frag_text), 1, LAYERS, BGRA, INPUT, FULL, ORDERED},
    {"8 layers, blended in the shader", S(frag_fetch), 1, LAYERS, BGRA, INPUT, FULL, FETCHED},
    {"8 passes, a layer each, blended in the shader", S(frag_fetch), 8, 1, BGRA, INPUT, FULL, FETCHED},
};
enum { CASES = sizeof(cases) / sizeof(cases[0]) };
static int runs(const Case* c) { return offered(c->kind) && (c->over < ORDERED || orders); }

static VkCommandBuffer cb;
static void barrier(VkImage image, VkImageLayout from) {
  VkImageMemoryBarrier2 b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
  b.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
  b.oldLayout = from;
  b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = image;
  b.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  VkDependencyInfo d = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  d.imageMemoryBarrierCount = 1;
  d.pImageMemoryBarriers = &b;
  CmdPipelineBarrier2(cb, &d);
}

int main(int argc, char** argv) {
  int quick = argc > 1 && !strcmp(argv[1], "--quick");  // one round, for a try off the phone
  void* lib = dlopen("libvulkan.so", 2);
  PFN_vkGetInstanceProcAddr get =
      lib ? (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr") : NULL;
  if (!get) {
    printf("FAILED no Vulkan\n");
    return 1;
  }
  PFN_vkCreateInstance make = (PFN_vkCreateInstance)get(NULL, "vkCreateInstance");
  VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, 0, "gpu-cost", 1, 0, 0,
                           VK_API_VERSION_1_3};
  VkInstanceCreateInfo ii = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, 0, 0, &app};
  VkInstance inst;
  check(make(&ii, NULL, &inst), "instance");
#define X(n) n = (PFN_vk##n)get(inst, "vk" #n);
  FUNCS(X)
#undef X
  uint32_t n = 1;
  VkResult found = EnumeratePhysicalDevices(inst, &n, &phys);
  if (found != VK_INCOMPLETE) check(found, "device");
  VkPhysicalDeviceProperties props;
  GetPhysicalDeviceProperties(phys, &props);
  GetPhysicalDeviceMemoryProperties(phys, &mem);
  static VkExtensionProperties ext[512];
  n = 512;
  EnumerateDeviceExtensionProperties(phys, NULL, &n, ext);
  for (uint32_t i = 0; i < n; i++) {
    const char* name = ext[i].extensionName;
    controls |= !strcmp(name, VK_EXT_IMAGE_COMPRESSION_CONTROL_EXTENSION_NAME);
    orders |= !strcmp(name, VK_EXT_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_EXTENSION_NAME);
    loops |= !strcmp(name, VK_EXT_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_EXTENSION_NAME);
  }
  VkPhysicalDeviceImageCompressionControlFeaturesEXT fc = {
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_COMPRESSION_CONTROL_FEATURES_EXT};
  VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
  VkPhysicalDeviceVulkan12Features f12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
                                          &f13};
  VkPhysicalDeviceFeatures2 f2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &f12};
  VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT fo = {
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT};
  VkPhysicalDeviceAttachmentFeedbackLoopLayoutFeaturesEXT fl = {
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_FEATURES_EXT};
  void** tail = &f13.pNext;
  if (controls) *tail = &fc, tail = &fc.pNext;
  if (orders) *tail = &fo, tail = &fo.pNext;
  if (loops) *tail = &fl;
  GetPhysicalDeviceFeatures2(phys, &f2);
  controls = controls && fc.imageCompressionControl;
  orders = orders && fo.rasterizationOrderColorAttachmentAccess;
  loops = loops && fl.attachmentFeedbackLoopLayout;
  VkPhysicalDeviceDriverProperties driver = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
  VkPhysicalDeviceProperties2 more = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &driver};
  GetPhysicalDeviceProperties2(phys, &more);
  printf("device: %s, driver %#x %s; compression control %d, raster order %d, feedback loop %d\n",
         props.deviceName, props.driverVersion, driver.driverInfo, controls, orders, loops);
  // Only what is used: robustness asked for would be a cost of its own.
  VkPhysicalDeviceImageCompressionControlFeaturesEXT wc = {
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_COMPRESSION_CONTROL_FEATURES_EXT, 0, VK_TRUE};
  VkPhysicalDeviceVulkan13Features w13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
  VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT wo = {
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT, 0,
      VK_TRUE};
  VkPhysicalDeviceAttachmentFeedbackLoopLayoutFeaturesEXT wl = {
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_FEATURES_EXT, 0, VK_TRUE};
  const char* names[3];
  uint32_t named = 0;
  tail = &w13.pNext;
  if (controls) {
    names[named++] = VK_EXT_IMAGE_COMPRESSION_CONTROL_EXTENSION_NAME;
    *tail = &wc, tail = &wc.pNext;
  }
  if (orders) {
    names[named++] = VK_EXT_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_EXTENSION_NAME;
    *tail = &wo, tail = &wo.pNext;
  }
  if (loops) {
    names[named++] = VK_EXT_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_EXTENSION_NAME;
    *tail = &wl;
  }
  w13.dynamicRendering = w13.synchronization2 = VK_TRUE;
  VkPhysicalDeviceVulkan12Features w12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
                                          &w13};
  w12.bufferDeviceAddress = w12.scalarBlockLayout = VK_TRUE;
  VkPhysicalDeviceFeatures2 want = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &w12};
  want.features.independentBlend = VK_TRUE;
  float one = 1;
  VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, 0, 0, 0, 1, &one};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &want, 0, 1, &qi};
  di.enabledExtensionCount = named;
  di.ppEnabledExtensionNames = names;
  check(CreateDevice(phys, &di, NULL, &dev), "device");
  if (controls)
    layout_of = (PFN_vkGetImageSubresourceLayout2EXT)get(inst, "vkGetImageSubresourceLayout2EXT");
  VkQueue queue;
  GetDeviceQueue(dev, 0, 0, &queue);

  VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size = 4096;
  bi.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
             VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
  VkBuffer buffer;
  check(CreateBuffer(dev, &bi, NULL, &buffer), "buffer");
  VkMemoryRequirements need;
  GetBufferMemoryRequirements(dev, buffer, &need);
  VkDeviceMemory bytes = memory(
      need, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 1);
  check(BindBufferMemory(dev, buffer, bytes, 0), "buffer memory");
  float* data;
  check(MapMemory(dev, bytes, 0, VK_WHOLE_SIZE, 0, (void**)&data), "map");
  for (int i = 0; i < 64; i++) data[i] = 0.01f + 0.001f * (float)(i / 4);
  VkBufferDeviceAddressInfo ai = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, 0, buffer};
  struct {
    uint64_t at, below;  // the address, and 2^31 less, which the translator starts from
    float v[28];
  } push = {GetBufferDeviceAddress(dev, &ai), 0, {0}};
  push.below = push.at - 0x80000000u;
  memcpy(push.v, data, sizeof(push.v));

  Image targets[FORMATS][KINDS];
  memset(targets, 0, sizeof(targets));
  for (int made = 0; made < KINDS + 2 * (FORMATS - 1); made++) {
    // Every kind of the screen's own format, and the others plain and uncompressed.
    int kind = made < KINDS ? made : (made - KINDS) % 2 ? UNPACKED : PLAIN;
    int format = made < KINDS ? 0 : 1 + (made - KINDS) / 2;
    if (!offered(kind)) continue;
    targets[format][kind] = image(formats_of[format], W, H, kind);
    if (!layout_of) continue;
    // What the driver made of it, in its own words: 0 is its lossless default, 4 is none.
    VkImageCompressionPropertiesEXT is = {VK_STRUCTURE_TYPE_IMAGE_COMPRESSION_PROPERTIES_EXT};
    VkSubresourceLayout2EXT is_laid = {VK_STRUCTURE_TYPE_SUBRESOURCE_LAYOUT_2_EXT, &is};
    VkImageSubresource2EXT of = {VK_STRUCTURE_TYPE_IMAGE_SUBRESOURCE_2_EXT, 0,
                                 {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0}};
    layout_of(dev, targets[format][kind].image, &of, &is_laid);
    printf("compression of %s, %s: %#x%s\n", format_names[format], kinds[kind], is.imageCompressionFlags,
           is.imageCompressionFlags & VK_IMAGE_COMPRESSION_DISABLED_EXT ? " (disabled)" : "");
  }
  Image source = image(BGRA, W, H, PLAIN), spare = image(HALF, W, H, PLAIN);

  VkSamplerCreateInfo si = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, 0, 0, VK_FILTER_LINEAR,
                            VK_FILTER_LINEAR};
  VkSampler sampler;
  check(CreateSampler(dev, &si, NULL, &sampler), "sampler");
  VkDescriptorType types[4] = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                               VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                               VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT};
  VkDescriptorSetLayoutBinding binds[4];
  VkDescriptorPoolSize sizes[4];
  for (uint32_t i = 0; i < 4; i++) {
    binds[i] = (VkDescriptorSetLayoutBinding){i, types[i], 1, VK_SHADER_STAGE_FRAGMENT_BIT, 0};
    sizes[i] = (VkDescriptorPoolSize){types[i], 1};
  }
  VkDescriptorSetLayoutCreateInfo li = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, 0, 0, 4,
                                        binds};
  VkDescriptorSetLayout layout;
  check(CreateDescriptorSetLayout(dev, &li, NULL, &layout), "set layout");
  VkPushConstantRange range = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, 128};
  VkPipelineLayoutCreateInfo pi = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, 0, 0, 1, &layout,
                                   1, &range};
  VkPipelineLayout pipe_layout;
  check(CreatePipelineLayout(dev, &pi, NULL, &pipe_layout), "layout");
  VkDescriptorPoolCreateInfo dpi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, 0, 0, 1, 4, sizes};
  VkDescriptorPool dpool;
  check(CreateDescriptorPool(dev, &dpi, NULL, &dpool), "set pool");
  VkDescriptorSetAllocateInfo dai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, 0, dpool, 1,
                                     &layout};
  VkDescriptorSet set;
  check(AllocateDescriptorSets(dev, &dai, &set), "set");
  VkDescriptorImageInfo dii = {sampler, source.view, VK_IMAGE_LAYOUT_GENERAL};
  VkDescriptorImageInfo own = {0, targets[0][INPUT].view, VK_IMAGE_LAYOUT_GENERAL};
  VkDescriptorBufferInfo dbi = {buffer, 0, 256};
  VkWriteDescriptorSet writes[4];
  for (uint32_t i = 0; i < 4; i++)
    writes[i] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, 0, set, i, 0, 1,
                                       types[i], i == 3 ? &own : &dii, &dbi, 0};
  UpdateDescriptorSets(dev, 4, writes, 0, NULL);

  // One subpass that renders to the target and may read it: without and with raster order.
  VkRenderPass object[2] = {0};
  VkFramebuffer frame[2] = {0};
  for (uint32_t ordered = 0; ordered < 1u + orders; ordered++) {
    VkAttachmentDescription ad = {0, BGRA, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_LOAD,
                                  VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                                  VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_GENERAL,
                                  VK_IMAGE_LAYOUT_GENERAL};
    VkAttachmentReference ref = {0, VK_IMAGE_LAYOUT_GENERAL};
    VkSubpassDescription sub = {0};
    sub.flags = ordered ? VK_SUBPASS_DESCRIPTION_RASTERIZATION_ORDER_ATTACHMENT_COLOR_ACCESS_BIT_EXT : 0;
    sub.inputAttachmentCount = sub.colorAttachmentCount = 1;
    sub.pInputAttachments = sub.pColorAttachments = &ref;
    VkRenderPassCreateInfo rpi = {VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, 0, 0, 1, &ad, 1, &sub};
    check(CreateRenderPass(dev, &rpi, NULL, &object[ordered]), "render pass");
    VkFramebufferCreateInfo fbi = {VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, 0, 0, object[ordered],
                                   1, &targets[0][INPUT].view, W, H, 1};
    check(CreateFramebuffer(dev, &fbi, NULL, &frame[ordered]), "framebuffer");
  }

  VkPipeline pipes[CASES];
  VkShaderModuleCreateInfo vi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, 0, 0, sizeof(vert),
                                 vert};
  VkShaderModule vs, fs;
  check(CreateShaderModule(dev, &vi, NULL, &vs), "vertex shader");
  for (int i = 0; i < CASES; i++) {
    const Case* c = &cases[i];
    pipes[i] = VK_NULL_HANDLE;
    if (!c->code || !runs(c)) continue;
    VkShaderModuleCreateInfo fi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, 0, 0, c->size,
                                   c->code};
    check(CreateShaderModule(dev, &fi, NULL, &fs), c->name);
    VkPipelineShaderStageCreateInfo stages[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, 0, 0, VK_SHADER_STAGE_VERTEX_BIT, vs,
         "main"},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, 0, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs,
         "main"}};
    VkPipelineVertexInputStateCreateInfo in = {
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia = {
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, 0, 0,
        VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
                                            0, 0, 1, 0, 1, 0};
    VkPipelineRasterizationStateCreateInfo rs = {
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo ms = {
        VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, 0, 0, VK_SAMPLE_COUNT_1_BIT};
    // Blended, so no layer hides the one under it from the GPU.
    VkPipelineColorBlendAttachmentState blend[2] = {
        {VK_TRUE, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD,
         VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD, 15}};
    if (c->over == FETCHED) blend[0].blendEnable = VK_FALSE;
    blend[1] = blend[0];
    blend[1].colorWriteMask = 0;
    VkPipelineColorBlendStateCreateInfo bs = {
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, 0, 0, 0, 0, 1u + !!c->second,
        blend};
    if (c->over >= ORDERED)
      bs.flags = VK_PIPELINE_COLOR_BLEND_STATE_CREATE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_BIT_EXT;
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, 0,
                                           0, 2, dyn};
    VkFormat formats[2] = {c->format, HALF};
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, 0, 0,
                                        1u + !!c->second, formats};
    VkGraphicsPipelineCreateInfo gi = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
                                       c->over ? NULL : &ri};
    if (c->over) gi.renderPass = object[c->over >= ORDERED];
    gi.stageCount = 2;
    gi.pStages = stages;
    gi.pVertexInputState = &in;
    gi.pInputAssemblyState = &ia;
    gi.pViewportState = &vp;
    gi.pRasterizationState = &rs;
    gi.pMultisampleState = &ms;
    gi.pColorBlendState = &bs;
    gi.pDynamicState = &ds;
    gi.layout = pipe_layout;
    check(CreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &gi, NULL, &pipes[i]), c->name);
  }

  VkCommandPoolCreateInfo ci = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, 0,
                                VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, 0};
  VkCommandPool pool;
  check(CreateCommandPool(dev, &ci, NULL, &pool), "pool");
  VkCommandBufferAllocateInfo cai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, 0, pool,
                                     VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
  check(AllocateCommandBuffers(dev, &cai, &cb), "command buffer");
  VkQueryPoolCreateInfo qpi = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, 0, 0,
                               VK_QUERY_TYPE_TIMESTAMP, 2};
  VkQueryPool times;
  check(CreateQueryPool(dev, &qpi, NULL, &times), "queries");
  VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  VkSubmitInfo submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount = 1;
  submit.pCommandBuffers = &cb;

  static double took[CASES][ROUNDS];
  int rounds = quick ? 1 : ROUNDS;
  for (int round = -1; round < rounds; round++) {  // the first warms the clock and is not kept
    for (int at = 0; at < CASES; at++) {
      int i = round & 1 ? CASES - 1 - at : at;
      const Case* c = &cases[i];
      if (!runs(c)) continue;
      Image to = targets[format_at(c->format)][c->kind];
      double best = 1e18;
      for (int again = 0; again < (quick ? 1 : 4); again++) {
        check(BeginCommandBuffer(cb, &begin), "begin");
        CmdResetQueryPool(cb, times, 0, 2);
        VkImageLayout from =
            round < 0 && !again ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL;
        barrier(to.image, from);
        barrier(source.image, from);
        barrier(spare.image, from);
        CmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, times, 0);
        for (int p = 0; p < c->passes; p++) {
          if (p) barrier(to.image, VK_IMAGE_LAYOUT_GENERAL);
          VkRenderingAttachmentInfo a[2] = {{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}};
          a[0].imageView = to.view;
          a[0].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
          a[0].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
          a[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
          a[1] = a[0];
          a[1].imageView = spare.view;
          a[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
          a[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
          VkRect2D whole = {{0, 0}, {W, H}}, small = {{512, 512}, {64, 64}};
          VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, 0, 0,
                                c->area == NARROW ? small : whole, 1, 0, 1u + !!c->second, a};
          VkRenderPassBeginInfo rb = {VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, 0,
                                      object[c->over >= ORDERED], frame[c->over >= ORDERED], whole};
          if (c->over) CmdBeginRenderPass(cb, &rb, VK_SUBPASS_CONTENTS_INLINE);
          else CmdBeginRendering(cb, &ri);
          if (c->code) {
            VkViewport v = {0, 0, W, H, 0, 1};
            CmdSetViewport(cb, 0, 1, &v);
            CmdSetScissor(cb, 0, 1, c->area == FULL ? &whole : &small);
            CmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipes[i]);
            CmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_layout, 0, 1, &set, 0,
                                  NULL);
            CmdPushConstants(cb, pipe_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, 128, &push);
            for (int d = 0; d < c->draws; d++) CmdDraw(cb, 3, 1, 0, 0);
          }
          if (c->over) CmdEndRenderPass(cb);
          else CmdEndRendering(cb);
        }
        barrier(to.image, VK_IMAGE_LAYOUT_GENERAL);
        CmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, times, 1);
        check(EndCommandBuffer(cb), "end");
        check(QueueSubmit(queue, 1, &submit, VK_NULL_HANDLE), "submit");
        check(QueueWaitIdle(queue), "wait");
        uint64_t t[2];
        check(GetQueryPoolResults(dev, times, 0, 2, sizeof(t), t, 8,
                                  VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT),
              "times");
        double ms = (double)(t[1] - t[0]) * props.limits.timestampPeriod / 1e6;
        if (ms < best) best = ms;
      }
      if (round >= 0) took[i][round] = best;
    }
  }
  printf("%-50s %8s %8s %8s\n", "case (ms for all of it)", "median", "least", "most");
  for (int i = 0; i < CASES; i++) {
    if (!runs(&cases[i])) {
      printf("%-50s not available\n", cases[i].name);
      continue;
    }
    double* v = took[i];
    for (int a = 1; a < rounds; a++)
      for (int b = a; b && v[b] < v[b - 1]; b--) {
        double swap = v[b];
        v[b] = v[b - 1];
        v[b - 1] = swap;
      }
    printf("%-50s %8.3f %8.3f %8.3f\n", cases[i].name, v[rounds / 2], v[0], v[rounds - 1]);
  }
  printf("done: %d cases\n", CASES);
  fflush(NULL);
  _exit(0);  // no handler of a driver's is of use here
  return 0;
}
