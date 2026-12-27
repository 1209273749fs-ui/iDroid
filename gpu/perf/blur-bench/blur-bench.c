// SPDX-License-Identifier: GPL-3.0-or-later
// What the App Library's blur costs on this GPU, and what the same picture costs drawn in other
// ways. iOS copies the screen into a 2048x2880 RGBA16Float texture and shrinks it to 288x384 with
// 16 samples a pixel; on the 18 Fold the two passes take 5 to 6 ms of an 8.3 ms frame. A pass
// timed inside iDroid does not say why: this times each cause alone, with nothing else drawing.
//
// Every line is the GPU's own time for one pass, the least and the median of many. The images are
// made as metal2vulkan makes them ("runtime"), or with one thing changed.
#define VK_NO_PROTOTYPES
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

#include "shaders.h"

#define INSTANCE_FNS(X)                                                                            \
    X(EnumeratePhysicalDevices) X(GetPhysicalDeviceProperties2) X(GetPhysicalDeviceFeatures2)      \
    X(GetPhysicalDeviceMemoryProperties) X(GetPhysicalDeviceQueueFamilyProperties)                 \
    X(EnumerateDeviceExtensionProperties) X(CreateDevice) X(GetDeviceProcAddr)
#define DEVICE_FNS(X)                                                                              \
    X(GetDeviceQueue) X(CreateImage) X(GetImageMemoryRequirements) X(AllocateMemory)               \
    X(BindImageMemory) X(CreateImageView) X(CreateSampler) X(CreateDescriptorSetLayout)            \
    X(CreatePipelineLayout) X(CreateShaderModule) X(CreateGraphicsPipelines)                       \
    X(CreateDescriptorPool) X(AllocateDescriptorSets) X(UpdateDescriptorSets)                      \
    X(CreateCommandPool) X(AllocateCommandBuffers) X(BeginCommandBuffer) X(EndCommandBuffer)       \
    X(CreateQueryPool) X(CmdResetQueryPool) X(CmdWriteTimestamp2) X(GetQueryPoolResults)           \
    X(CmdPipelineBarrier2) X(CmdBeginRendering) X(CmdEndRendering) X(CmdBindPipeline)              \
    X(CmdBindDescriptorSets) X(CmdPushConstants) X(CmdSetViewport) X(CmdSetScissor) X(CmdDraw)     \
    X(QueueSubmit) X(QueueWaitIdle)
#define DECLARE(name) static PFN_vk##name vk##name;
INSTANCE_FNS(DECLARE)
DEVICE_FNS(DECLARE)
static PFN_vkGetImageSubresourceLayout2EXT vkGetImageSubresourceLayout2EXT;

static void must(int ok, const char *what) {
    if (ok) return;
    printf("blur-bench: failed: %s\n", what);
    exit(1);
}
#define VK(call) must((call) == VK_SUCCESS, #call)

enum { SCREEN_W = 2007, SCREEN_H = 2853, WIDE = 2048, HIGH = 2880, REPS = 8, ROUNDS = 24 };

static VkPhysicalDevice phys;
static VkDevice dev;
static VkQueue queue;
static VkPhysicalDeviceMemoryProperties memory;
static float tick;
static int can_control;
static VkSampler sampler;
static VkDescriptorSetLayout set_layout;
static VkPipelineLayout layout;
static VkDescriptorPool sets;
static VkCommandBuffer cmd;
static VkQueryPool queries;

struct target {
    VkImage image;
    VkImageView view;
    VkDescriptorSet set;
    VkFormat format;
    uint32_t w, h;
    int general;  // At home in the general layout, as the runtime keeps its render targets.
};

static struct target make(const char *name, VkFormat format, uint32_t w, uint32_t h, int runtime,
                          int compressed) {
    struct target t = {.format = format, .w = w, .h = h, .general = runtime};
    VkImageCompressionControlEXT off = {VK_STRUCTURE_TYPE_IMAGE_COMPRESSION_CONTROL_EXT};
    off.flags = VK_IMAGE_COMPRESSION_DISABLED_EXT;
    VkImageCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.pNext = !compressed && can_control ? &off : NULL;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = (VkExtent3D){w, h, 1};
    info.mipLevels = info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (runtime)
        info.usage |= VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                      VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VK(vkCreateImage(dev, &info, NULL, &t.image));
    VkMemoryRequirements needs;
    vkGetImageMemoryRequirements(dev, t.image, &needs);
    uint32_t type = 0;
    while (type < memory.memoryTypeCount &&
           !((needs.memoryTypeBits >> type & 1) &&
             (memory.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)))
        type++;
    must(type < memory.memoryTypeCount, "a memory type for an image");
    VkMemoryAllocateInfo room = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    room.allocationSize = needs.size;
    room.memoryTypeIndex = type;
    VkDeviceMemory block;
    VK(vkAllocateMemory(dev, &room, NULL, &block));
    VK(vkBindImageMemory(dev, t.image, block, 0));
    VkImageViewCreateInfo view = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = t.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VK(vkCreateImageView(dev, &view, NULL, &t.view));
    VkDescriptorSetAllocateInfo ask = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ask.descriptorPool = sets;
    ask.descriptorSetCount = 1;
    ask.pSetLayouts = &set_layout;
    VK(vkAllocateDescriptorSets(dev, &ask, &t.set));
    VkDescriptorImageInfo bound = {sampler, t.view, runtime
                                                        ? VK_IMAGE_LAYOUT_GENERAL
                                                        : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = t.set;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &bound;
    vkUpdateDescriptorSets(dev, 1, &write, 0, NULL);

    printf("image %-28s %ux%u, %.1f MiB", name, w, h, needs.size / 1048576.0);
    if (can_control && vkGetImageSubresourceLayout2EXT) {
        VkImageCompressionPropertiesEXT is = {VK_STRUCTURE_TYPE_IMAGE_COMPRESSION_PROPERTIES_EXT};
        VkSubresourceLayout2EXT laid = {VK_STRUCTURE_TYPE_SUBRESOURCE_LAYOUT_2_EXT, &is, {0}};
        VkImageSubresource2EXT of = {VK_STRUCTURE_TYPE_IMAGE_SUBRESOURCE_2_EXT, NULL,
                                     {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0}};
        vkGetImageSubresourceLayout2EXT(dev, t.image, &of, &laid);
        const uint32_t flags = is.imageCompressionFlags;
        printf(", compression 0x%x (%s)", flags,
               flags & VK_IMAGE_COMPRESSION_DISABLED_EXT ? "none" : "the driver's own");
    } else if (!compressed) {
        printf(", compression left as it is: this driver has no control of it");
    }
    printf("\n");
    return t;
}

static VkPipeline pipeline(const uint32_t *code, size_t len, VkFormat format) {
    VkShaderModuleCreateInfo v = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    v.codeSize = sizeof(cover_vert);
    v.pCode = cover_vert;
    VkShaderModuleCreateInfo f = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    f.codeSize = len;
    f.pCode = code;
    VkPipelineShaderStageCreateInfo stages[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    VK(vkCreateShaderModule(dev, &v, NULL, &stages[0].module));
    VK(vkCreateShaderModule(dev, &f, NULL, &stages[1].module));
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[0].pName = stages[1].pName = "main";
    VkPipelineVertexInputStateCreateInfo in = {
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo assembly = {
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport = {
        VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster = {
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo samples = {
        VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState mask = {.colorWriteMask = 15};
    VkPipelineColorBlendStateCreateInfo blend = {
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.attachmentCount = 1;
    blend.pAttachments = &mask;
    const VkDynamicState at_draw[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic = {
        VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = at_draw;
    VkPipelineRenderingCreateInfo rendering = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachmentFormats = &format;
    VkGraphicsPipelineCreateInfo info = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.pNext = &rendering;
    info.stageCount = 2;
    info.pStages = stages;
    info.pVertexInputState = &in;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &samples;
    info.pColorBlendState = &blend;
    info.pDynamicState = &dynamic;
    info.layout = layout;
    VkPipeline made;
    VK(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &info, NULL, &made));
    return made;
}

static void move(const struct target *t, VkImageLayout from, VkImageLayout to, int drawn) {
    VkImageMemoryBarrier2 b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    const VkPipelineStageFlags2 target = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    const VkPipelineStageFlags2 read = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    b.srcStageMask = drawn ? target : read;
    b.srcAccessMask = drawn ? VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT : 0;
    b.dstStageMask = drawn ? read : target;
    b.dstAccessMask = drawn ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT
                            : VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT |
                                  VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    b.oldLayout = from;
    b.newLayout = to;
    b.image = t->image;
    b.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo all = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    all.imageMemoryBarrierCount = 1;
    all.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &all);
}

struct step {
    const struct target *from, *to;
    VkPipeline draw;
    VkAttachmentLoadOp load;
    uint32_t w, h;  // What it covers of `to`.
};

static void pass(const struct step *s) {
    const struct target *t = s->to;
    const VkImageLayout read =
        t->general ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const VkImageLayout draw =
        t->general ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    move(t, read, draw, 0);
    VkRenderingAttachmentInfo color = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = t->view;
    color.imageLayout = draw;
    color.loadOp = s->load;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo info = {VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.renderArea.extent = (VkExtent2D){t->w, t->h};
    info.layerCount = 1;
    info.colorAttachmentCount = 1;
    info.pColorAttachments = &color;
    vkCmdBeginRendering(cmd, &info);
    const VkViewport port = {0, 0, (float)s->w, (float)s->h, 0, 1};
    const VkRect2D cut = {{0, 0}, {s->w, s->h}};
    vkCmdSetViewport(cmd, 0, 1, &port);
    vkCmdSetScissor(cmd, 0, 1, &cut);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, s->draw);
    const struct target *from = s->from ? s->from : t;
    if (s->from)
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &from->set, 0,
                                NULL);
    const float texel[2] = {1.0f / from->w, 1.0f / from->h};
    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof texel, texel);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
    move(t, draw, read, 1);
}

static void begin(void) {
    VkCommandBufferBeginInfo info = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK(vkBeginCommandBuffer(cmd, &info));
}

static void send(void) {
    VK(vkEndCommandBuffer(cmd));
    VkSubmitInfo info = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
    info.commandBufferCount = 1;
    info.pCommandBuffers = &cmd;
    VK(vkQueueSubmit(queue, 1, &info, VK_NULL_HANDLE));
    VK(vkQueueWaitIdle(queue));
}

static void ready(const struct target *t) {
    begin();
    move(t, VK_IMAGE_LAYOUT_UNDEFINED,
         t->general ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0);
    send();
}

static int by_size(const void *a, const void *b) {
    const double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

// The time of `n` steps in a row, each waiting for the one before as a blur's do.
static void run(const char *name, const struct step *steps, int n) {
    double ms[ROUNDS];
    for (int round = 0; round < ROUNDS; round++) {
        begin();
        vkCmdResetQueryPool(cmd, queries, 0, 2);
        vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, queries, 0);
        for (int rep = 0; rep < REPS; rep++)
            for (int i = 0; i < n; i++) pass(&steps[i]);
        vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, queries, 1);
        send();
        uint64_t at[2];
        VK(vkGetQueryPoolResults(dev, queries, 0, 2, sizeof at, at, 8,
                                 VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT));
        ms[round] = (at[1] - at[0]) * (double)tick / 1e6 / REPS;
    }
    // The first rounds bring the GPU's clock up.
    qsort(ms + 4, ROUNDS - 4, sizeof *ms, by_size);
    printf("%-58s %6.3f ms at best, %6.3f in the middle\n", name, ms[4], ms[4 + (ROUNDS - 4) / 2]);
    fflush(stdout);
}

static void open_device(void) {
    void *lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (!lib) lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    must(lib != NULL, "libvulkan.so");
    PFN_vkGetInstanceProcAddr get = (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr");
    must(get != NULL, "vkGetInstanceProcAddr");
    PFN_vkCreateInstance create = (PFN_vkCreateInstance)get(NULL, "vkCreateInstance");
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo info = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    info.pApplicationInfo = &app;
    VkInstance instance;
    VK(create(&info, NULL, &instance));
#define LOAD_I(name)                                                                               \
    must((vk##name = (PFN_vk##name)get(instance, "vk" #name)) != NULL, "vk" #name);
    INSTANCE_FNS(LOAD_I)
    uint32_t count = 1;
    vkEnumeratePhysicalDevices(instance, &count, &phys);
    must(count == 1, "a Vulkan device");
    VkPhysicalDeviceDriverProperties driver = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 is = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &driver, {0}};
    vkGetPhysicalDeviceProperties2(phys, &is);
    must(is.properties.apiVersion >= VK_API_VERSION_1_3, "Vulkan 1.3");
    printf("device %s, driver 0x%x %s %s\n", is.properties.deviceName, is.properties.driverVersion,
           driver.driverName, driver.driverInfo);
    tick = is.properties.limits.timestampPeriod;
    vkGetPhysicalDeviceMemoryProperties(phys, &memory);

    uint32_t extensions = 0;
    vkEnumerateDeviceExtensionProperties(phys, NULL, &extensions, NULL);
    VkExtensionProperties *has = calloc(extensions, sizeof *has);
    must(has != NULL, "memory");
    vkEnumerateDeviceExtensionProperties(phys, NULL, &extensions, has);
    for (uint32_t i = 0; i < extensions; i++)
        can_control |= !strcmp(has[i].extensionName, "VK_EXT_image_compression_control");
    free(has);
    VkPhysicalDeviceImageCompressionControlFeaturesEXT control = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_COMPRESSION_CONTROL_FEATURES_EXT};
    VkPhysicalDeviceFeatures2 features = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &control,
                                          {0}};
    if (can_control) {
        vkGetPhysicalDeviceFeatures2(phys, &features);
        can_control = control.imageCompressionControl;
    }
    VkQueueFamilyProperties families[16];
    uint32_t family = 0, n = 16;
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &n, families);
    while (family < n && !((families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) &&
                           families[family].timestampValidBits))
        family++;
    must(family < n, "a graphics queue with timestamps");
    const float one = 1;
    VkDeviceQueueCreateInfo q = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    q.queueFamilyIndex = family;
    q.queueCount = 1;
    q.pQueuePriorities = &one;
    VkPhysicalDeviceVulkan13Features v13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    v13.dynamicRendering = v13.synchronization2 = VK_TRUE;
    control.imageCompressionControl = VK_TRUE;
    control.pNext = NULL;
    v13.pNext = can_control ? &control : NULL;
    const char *name = "VK_EXT_image_compression_control";
    VkDeviceCreateInfo d = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    d.pNext = &v13;
    d.queueCreateInfoCount = 1;
    d.pQueueCreateInfos = &q;
    d.enabledExtensionCount = can_control ? 1 : 0;
    d.ppEnabledExtensionNames = &name;
    VK(vkCreateDevice(phys, &d, NULL, &dev));
#define LOAD_D(name)                                                                               \
    must((vk##name = (PFN_vk##name)vkGetDeviceProcAddr(dev, "vk" #name)) != NULL, "vk" #name);
    DEVICE_FNS(LOAD_D)
    if (can_control)
        vkGetImageSubresourceLayout2EXT = (PFN_vkGetImageSubresourceLayout2EXT)vkGetDeviceProcAddr(
            dev, "vkGetImageSubresourceLayout2EXT");
    vkGetDeviceQueue(dev, family, 0, &queue);

    VkSamplerCreateInfo s = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    s.magFilter = s.minFilter = VK_FILTER_LINEAR;
    s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK(vkCreateSampler(dev, &s, NULL, &sampler));
    VkDescriptorSetLayoutBinding binding = {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
                                            VK_SHADER_STAGE_FRAGMENT_BIT, NULL};
    VkDescriptorSetLayoutCreateInfo set = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    set.bindingCount = 1;
    set.pBindings = &binding;
    VK(vkCreateDescriptorSetLayout(dev, &set, NULL, &set_layout));
    const VkPushConstantRange range = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, 8};
    VkPipelineLayoutCreateInfo l = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    l.setLayoutCount = 1;
    l.pSetLayouts = &set_layout;
    l.pushConstantRangeCount = 1;
    l.pPushConstantRanges = &range;
    VK(vkCreatePipelineLayout(dev, &l, NULL, &layout));
    const VkDescriptorPoolSize size = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 32};
    VkDescriptorPoolCreateInfo p = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    p.maxSets = 32;
    p.poolSizeCount = 1;
    p.pPoolSizes = &size;
    VK(vkCreateDescriptorPool(dev, &p, NULL, &sets));
    VkCommandPoolCreateInfo c = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    c.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    c.queueFamilyIndex = family;
    VkCommandPool pool;
    VK(vkCreateCommandPool(dev, &c, NULL, &pool));
    VkCommandBufferAllocateInfo a = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    a.commandPool = pool;
    a.commandBufferCount = 1;
    VK(vkAllocateCommandBuffers(dev, &a, &cmd));
    VkQueryPoolCreateInfo times = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    times.queryType = VK_QUERY_TYPE_TIMESTAMP;
    times.queryCount = 2;
    VK(vkCreateQueryPool(dev, &times, NULL, &queries));
}

int main(void) {
    open_device();
    const VkFormat half = VK_FORMAT_R16G16B16A16_SFLOAT, byte = VK_FORMAT_B8G8R8A8_UNORM;
#define P(code, format) pipeline(code, sizeof(code), format)
    const VkPipeline fill = P(picture_frag, byte);
    const VkPipeline copy = P(copy_frag, half), copy8 = P(copy_frag, byte);
    const VkPipeline down8 = P(down8_frag, half), down4 = P(down4_frag, half);

    const struct target screen = make("screen", byte, SCREEN_W, SCREEN_H, 1, 1);
    const struct target small = make("small", half, 288, 384, 1, 1);
    const struct target middle = make("half size", half, WIDE / 2, HIGH / 2, 1, 1);
    const struct {
        const char *name;
        struct target t;
    } kinds[] = {
        {"runtime", make("runtime", half, WIDE, HIGH, 1, 1)},
        {"least usage", make("least usage", half, WIDE, HIGH, 0, 1)},
        {"no compression", make("no compression", half, WIDE, HIGH, 1, 0)},
        {"8 bits", make("8 bits", byte, WIDE, HIGH, 1, 1)},
    };
    ready(&screen);
    ready(&small);
    ready(&middle);
    for (int i = 0; i < 4; i++) ready(&kinds[i].t);
    begin();
    pass(&(struct step){NULL, &screen, fill, VK_ATTACHMENT_LOAD_OP_CLEAR, SCREEN_W, SCREEN_H});
    send();

    const VkAttachmentLoadOp keep = VK_ATTACHMENT_LOAD_OP_LOAD;
    const VkAttachmentLoadOp drop = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    const VkAttachmentLoadOp wipe = VK_ATTACHMENT_LOAD_OP_CLEAR;
    char name[128];
#define RUN(what, ...)                                                                             \
    do {                                                                                           \
        const struct step list[] = {__VA_ARGS__};                                                  \
        snprintf(name, sizeof name, "%s: %s", kinds[i].name, what);                                \
        run(name, list, sizeof list / sizeof *list);                                               \
    } while (0)
    for (int i = 0; i < 4; i++) {
        const struct target *t = &kinds[i].t;
        const VkPipeline c = t->format == byte ? copy8 : copy;
        const struct step took = {&screen, t, c, keep, SCREEN_W, SCREEN_H};
        RUN("copy the screen, old content loaded", took);
        RUN("copy the screen, old content dropped", {&screen, t, c, drop, SCREEN_W, SCREEN_H});
        RUN("copy the screen, old content cleared", {&screen, t, c, wipe, SCREEN_W, SCREEN_H});
        RUN("shrink 8 times, 16 samples", {t, &small, down8, wipe, 256, 360});
        RUN("shrink 4 times, 4 samples", {t, &middle, down4, wipe, 512, 720});
        RUN("shrink 2 times then 4 times, the same picture", {t, &middle, copy, wipe, 1024, 1440},
            {&middle, &small, down4, wipe, 256, 360});
        RUN("copy, then shrink 8 times", took, {t, &small, down8, wipe, 256, 360});
    }
    printf("blur-bench: done\n");
    return 0;
}
