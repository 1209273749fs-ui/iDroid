// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan.h>

// Independent NDK producer for the display-link fixture. Same AHB and
// foreign-queue handoff as the presenter, no guest or Vulkan window.
class VulkanInput {
    VkInstance instance{};
    VkPhysicalDevice physical{};
    VkDevice device{};
    VkQueue queue{};
    VkCommandPool pool{};
    uint32_t family{};
    PFN_vkGetAndroidHardwareBufferPropertiesANDROID properties{};
    PFN_vkImportSemaphoreFdKHR import_fd{};
    PFN_vkGetSemaphoreFdKHR export_fd{};
    static constexpr auto type = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT;
    struct Image {
        VkImage image{}, promoted{};
        VkDeviceMemory texture_memory{};
        bool initialized{};
        VkBuffer source{};
        VkDeviceMemory backing{};
        uint32_t width{}, height{}, pitch{};
        VkDeviceMemory memory{};
        VkCommandBuffer cmd{};
        VkSemaphore ready{}, reuse{};
        VkFence done{};
        bool used{};
    } images[4];

    void init() {
        VkApplicationInfo app{};
        app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo ic{};
        ic.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ic.pApplicationInfo = &app;
        assert(!vkCreateInstance(&ic, nullptr, &instance));
        uint32_t n = 1;
        VkResult result = vkEnumeratePhysicalDevices(instance, &n, &physical);
        assert(n && (result == VK_SUCCESS || result == VK_INCOMPLETE));
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, nullptr);
        std::vector<VkQueueFamilyProperties> queues(n);
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, queues.data());
        while (family < n && !(queues[family].queueFlags & VK_QUEUE_GRAPHICS_BIT)) ++family;
        assert(family < n);
        float priority = 1;
        VkDeviceQueueCreateInfo qc{};
        qc.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        qc.queueFamilyIndex = family;
        qc.queueCount = 1;
        qc.pQueuePriorities = &priority;
        const char* extensions[] = {"VK_ANDROID_external_memory_android_hardware_buffer",
            "VK_EXT_queue_family_foreign", "VK_KHR_external_semaphore_fd"};
        VkDeviceCreateInfo dc{};
        dc.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        dc.queueCreateInfoCount = 1;
        dc.pQueueCreateInfos = &qc;
        dc.enabledExtensionCount = 3;
        dc.ppEnabledExtensionNames = extensions;
        assert(!vkCreateDevice(physical, &dc, nullptr, &device));
        vkGetDeviceQueue(device, family, 0, &queue);
        properties = (PFN_vkGetAndroidHardwareBufferPropertiesANDROID)
            vkGetDeviceProcAddr(device, "vkGetAndroidHardwareBufferPropertiesANDROID");
        import_fd = (PFN_vkImportSemaphoreFdKHR)vkGetDeviceProcAddr(device, "vkImportSemaphoreFdKHR");
        export_fd = (PFN_vkGetSemaphoreFdKHR)vkGetDeviceProcAddr(device, "vkGetSemaphoreFdKHR");
        assert(properties && import_fd && export_fd);
        VkCommandPoolCreateInfo pc{};
        pc.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pc.queueFamilyIndex = family;
        assert(!vkCreateCommandPool(device, &pc, nullptr, &pool));
    }

 public:
    unsigned texture_reads = 0, buffer_reads = 0;
    void attach(unsigned slot, AHardwareBuffer* b) {
        if (!device) init();
        auto& s = images[slot];
        AHardwareBuffer_Desc desc{};
        AHardwareBuffer_describe(b, &desc);
        VkAndroidHardwareBufferPropertiesANDROID props{};
        props.sType = VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_PROPERTIES_ANDROID;
        assert(!properties(device, b, &props) && props.memoryTypeBits);
        VkExternalMemoryImageCreateInfo external{};
        external.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
        external.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID;
        VkImageCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ci.pNext = &external;
        ci.imageType = VK_IMAGE_TYPE_2D;
        ci.format = VK_FORMAT_R8G8B8A8_UNORM;
        ci.extent = {desc.width, desc.height, 1};
        ci.mipLevels = ci.arrayLayers = 1;
        ci.samples = VK_SAMPLE_COUNT_1_BIT;
        ci.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                   VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        assert(!vkCreateImage(device, &ci, nullptr, &s.image));
        VkMemoryDedicatedAllocateInfo dedicated{};
        dedicated.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
        dedicated.image = s.image;
        VkImportAndroidHardwareBufferInfoANDROID ahb{};
        ahb.sType = VK_STRUCTURE_TYPE_IMPORT_ANDROID_HARDWARE_BUFFER_INFO_ANDROID;
        ahb.pNext = &dedicated;
        ahb.buffer = b;
        VkMemoryAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        alloc.pNext = &ahb;
        alloc.allocationSize = props.allocationSize;
        alloc.memoryTypeIndex = __builtin_ctz(props.memoryTypeBits);
        assert(!vkAllocateMemory(device, &alloc, nullptr, &s.memory));
        assert(!vkBindImageMemory(device, s.image, s.memory, 0));
        // Model a pitched GPU surface. Its bytes never visit a host mapping.
        s.width = desc.width;
        s.height = desc.height;
        s.pitch = desc.width + 16;
        VkBufferCreateInfo bc{};
        bc.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bc.size = VkDeviceSize(s.pitch) * s.height * 4;
        bc.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        assert(!vkCreateBuffer(device, &bc, nullptr, &s.source));
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(device, s.source, &req);
        VkPhysicalDeviceMemoryProperties types{};
        vkGetPhysicalDeviceMemoryProperties(physical, &types);
        uint32_t index = 0;
        while (index < types.memoryTypeCount && (!(req.memoryTypeBits & (1u << index)) ||
               !(types.memoryTypes[index].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))) ++index;
        assert(index < types.memoryTypeCount);
        alloc.pNext = nullptr;
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = index;
        assert(!vkAllocateMemory(device, &alloc, nullptr, &s.backing));
        assert(!vkBindBufferMemory(device, s.source, s.backing, 0));
        if (getenv("TM_TEXTURE")) {
            ci.pNext = nullptr;
            ci.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            assert(!vkCreateImage(device, &ci, nullptr, &s.promoted));
            vkGetImageMemoryRequirements(device, s.promoted, &req);
            alloc.allocationSize = req.size;
            assert(req.memoryTypeBits);
            alloc.memoryTypeIndex = __builtin_ctz(req.memoryTypeBits);
            assert(!vkAllocateMemory(device, &alloc, nullptr, &s.texture_memory));
            assert(!vkBindImageMemory(device, s.promoted, s.texture_memory, 0));
        }
        VkCommandBufferAllocateInfo ca{};
        ca.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        ca.commandPool = pool;
        ca.commandBufferCount = 1;
        assert(!vkAllocateCommandBuffers(device, &ca, &s.cmd));
        VkFenceCreateInfo fc{};
        fc.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        assert(!vkCreateFence(device, &fc, nullptr, &s.done));
        VkSemaphoreCreateInfo sc{};
        sc.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        assert(!vkCreateSemaphore(device, &sc, nullptr, &s.reuse));
        VkExportSemaphoreCreateInfo ex{};
        ex.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO;
        ex.handleTypes = type;
        sc.pNext = &ex;
        assert(!vkCreateSemaphore(device, &sc, nullptr, &s.ready));
    }

    int submit(unsigned slot, unsigned frame, int last) {
        auto& s = images[slot];
        if (s.used) {
            assert(!vkWaitForFences(device, 1, &s.done, VK_TRUE, 2000000000));
            assert(!vkResetFences(device, 1, &s.done));
        }
        if (last >= 0) {
            VkImportSemaphoreFdInfoKHR in{};
            in.sType = VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_FD_INFO_KHR;
            in.semaphore = s.reuse;
            in.flags = VK_SEMAPHORE_IMPORT_TEMPORARY_BIT;
            in.handleType = type;
            in.fd = last;
            assert(!import_fd(device, &in));
        }
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        assert(!vkBeginCommandBuffer(s.cmd, &begin));
        VkImageMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.image = s.image;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_FOREIGN_EXT;
        barrier.dstQueueFamilyIndex = family;
        barrier.oldLayout = s.used ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(s.cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
        // A distinct top quarter exposes wrong stride, rotation or stale frames.
        VkDeviceSize boundary = VkDeviceSize(s.height / 4) * s.pitch * 4;
        uint32_t pixel = 0xff000000 | (frame << 16);
        vkCmdFillBuffer(s.cmd, s.source, 0, boundary, pixel | 0x004000);
        vkCmdFillBuffer(s.cmd, s.source, boundary, VK_WHOLE_SIZE, pixel);
        VkMemoryBarrier filled{};
        filled.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        filled.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        filled.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(s.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 1, &filled, 0, nullptr, 0, nullptr);
        VkBufferImageCopy region{};
        region.bufferRowLength = s.pitch;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {s.width, s.height, 1};
        // Simulate promotion: a newer texture can supersede the backing
        // buffer. Poison that buffer before handing off the texture.
        if (s.promoted && (frame % 3 != 0)) {
            ++texture_reads;
            VkImageMemoryBarrier texture = barrier;
            texture.image = s.promoted;
            texture.srcQueueFamilyIndex = texture.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            texture.oldLayout = s.initialized ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
            texture.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            texture.srcAccessMask = s.initialized ? VK_ACCESS_TRANSFER_READ_BIT : 0;
            vkCmdPipelineBarrier(s.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 0, 0, nullptr, 0, nullptr, 1, &texture);
            vkCmdCopyBufferToImage(s.cmd, s.source, s.promoted, texture.newLayout, 1, &region);
            texture.oldLayout = texture.newLayout;
            texture.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            texture.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            texture.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            vkCmdPipelineBarrier(s.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 0, 0, nullptr, 0, nullptr, 1, &texture);
            vkCmdFillBuffer(s.cmd, s.source, 0, VK_WHOLE_SIZE, 0xffff00ff);
            VkImageCopy copy{};
            copy.srcSubresource = copy.dstSubresource = region.imageSubresource;
            copy.extent = region.imageExtent;
            vkCmdCopyImage(s.cmd, s.promoted, texture.newLayout, s.image,
                           VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
            s.initialized = true;
        } else {
            ++buffer_reads;
            vkCmdCopyBufferToImage(s.cmd, s.source, s.image, VK_IMAGE_LAYOUT_GENERAL, 1, &region);
        }
        barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        std::swap(barrier.srcQueueFamilyIndex, barrier.dstQueueFamilyIndex);
        std::swap(barrier.srcAccessMask, barrier.dstAccessMask);
        vkCmdPipelineBarrier(s.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
        assert(!vkEndCommandBuffer(s.cmd));
        VkPipelineStageFlags stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        VkSubmitInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        info.waitSemaphoreCount = last >= 0;
        info.pWaitSemaphores = &s.reuse;
        info.pWaitDstStageMask = &stage;
        info.commandBufferCount = 1;
        info.pCommandBuffers = &s.cmd;
        info.signalSemaphoreCount = 1;
        info.pSignalSemaphores = &s.ready;
        assert(!vkQueueSubmit(queue, 1, &info, s.done));
        s.used = true;
        VkSemaphoreGetFdInfoKHR get{};
        get.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR;
        get.semaphore = s.ready;
        get.handleType = type;
        int fd = -1;
        assert(!export_fd(device, &get, &fd));
        return fd;
    }

    void finish() {
        assert(!vkDeviceWaitIdle(device));
        vkDestroyCommandPool(device, pool, nullptr);
        for (auto& s : images) if (s.image) {
            vkDestroySemaphore(device, s.ready, nullptr);
            vkDestroySemaphore(device, s.reuse, nullptr);
            vkDestroyFence(device, s.done, nullptr);
            if (s.promoted) {
                vkDestroyImage(device, s.promoted, nullptr);
                vkFreeMemory(device, s.texture_memory, nullptr);
            }
            vkDestroyBuffer(device, s.source, nullptr);
            vkFreeMemory(device, s.backing, nullptr);
            vkDestroyImage(device, s.image, nullptr);
            vkFreeMemory(device, s.memory, nullptr);
        }
        assert(texture_reads + buffer_reads == 47);
        if (getenv("TM_TEXTURE")) assert(texture_reads && buffer_reads);
        printf("Vulkan source: %u image, %u buffer\n", texture_reads, buffer_reads);
        vkDestroyDevice(device, nullptr);
        vkDestroyInstance(instance, nullptr);
    }
};
