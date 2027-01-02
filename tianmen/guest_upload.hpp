// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan.h>

#include <vector>
#include <cstring>
#include <poll.h>
#include <unistd.h>

// The serial guest worker owns one fixed-size pool for the app process.
// A failure quarantines the pool instead of destroying in-flight images.
// No commands reference the shared guest page after vkCmdUpdateBuffer.
template<uint32_t W, uint32_t H, bool Mapped=false>
class SizedUpload {
    static_assert(W && H && W <= 4096 && H <= 4096);
    bool stopped = false;
    uint64_t next = 0;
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
        AHardwareBuffer* buffer{};
        VkImage image{};
        int sampled{-1};
        VkBuffer source{};
        VkDeviceMemory backing{};
        uint32_t width{}, height{}, pitch{};
        VkDeviceMemory memory{};
        VkCommandBuffer cmd{};
        VkSemaphore ready{}, reuse{};
        VkFence done{};
        void* mapped{};
        bool used{};
    } images[4];

    bool init() {
        VkApplicationInfo app{};
        app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo ic{};
        ic.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ic.pApplicationInfo = &app;
        if (vkCreateInstance(&ic, nullptr, &instance) != VK_SUCCESS) return false;
        uint32_t n = 1;
        VkResult result = vkEnumeratePhysicalDevices(instance, &n, &physical);
        if (!(n && (result == VK_SUCCESS || result == VK_INCOMPLETE))) return false;
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, nullptr);
        std::vector<VkQueueFamilyProperties> queues(n);
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, queues.data());
        while (family < n && !(queues[family].queueFlags & VK_QUEUE_GRAPHICS_BIT)) ++family;
        if (family >= n) return false;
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
        if (vkCreateDevice(physical, &dc, nullptr, &device) != VK_SUCCESS) return false;
        vkGetDeviceQueue(device, family, 0, &queue);
        properties = (PFN_vkGetAndroidHardwareBufferPropertiesANDROID)
            vkGetDeviceProcAddr(device, "vkGetAndroidHardwareBufferPropertiesANDROID");
        import_fd = (PFN_vkImportSemaphoreFdKHR)vkGetDeviceProcAddr(device, "vkImportSemaphoreFdKHR");
        export_fd = (PFN_vkGetSemaphoreFdKHR)vkGetDeviceProcAddr(device, "vkGetSemaphoreFdKHR");
        if (!(properties && import_fd && export_fd)) return false;
        VkCommandPoolCreateInfo pc{};
        pc.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pc.queueFamilyIndex = family;
        if (vkCreateCommandPool(device, &pc, nullptr, &pool) != VK_SUCCESS) return false;
        return true;
    }

    bool attach(Image& s) {
        AHardwareBuffer_Desc desc{};
        desc.width=W;
        desc.height=H;
        desc.layers=1;
        desc.format=AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
        desc.usage=AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE;
        if (AHardwareBuffer_allocate(&desc, &s.buffer) != 0) return false;
        auto b = s.buffer;
        VkAndroidHardwareBufferPropertiesANDROID props{};
        props.sType = VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_PROPERTIES_ANDROID;
        if (properties(device, b, &props) != VK_SUCCESS || !props.memoryTypeBits) return false;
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
        if (vkCreateImage(device, &ci, nullptr, &s.image) != VK_SUCCESS) return false;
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
        if (vkAllocateMemory(device, &alloc, nullptr, &s.memory) != VK_SUCCESS) return false;
        if (vkBindImageMemory(device, s.image, s.memory, 0) != VK_SUCCESS) return false;
        // Tight RGBA rows are recorded inline, without a persistent host mapping.
        s.width = desc.width;
        s.height = desc.height;
        s.pitch = desc.width;
        VkBufferCreateInfo bc{};
        bc.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bc.size = VkDeviceSize(s.pitch) * s.height * 4;
        bc.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        if (vkCreateBuffer(device, &bc, nullptr, &s.source) != VK_SUCCESS) return false;
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(device, s.source, &req);
        VkPhysicalDeviceMemoryProperties types{};
        vkGetPhysicalDeviceMemoryProperties(physical, &types);
        constexpr VkMemoryPropertyFlags need = Mapped
            ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
            : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        uint32_t index = 0;
        while (index < types.memoryTypeCount && (!(req.memoryTypeBits & (1u << index)) ||
               (types.memoryTypes[index].propertyFlags & need) != need)) ++index;
        if (index >= types.memoryTypeCount) return false;
        alloc.pNext = nullptr;
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = index;
        if (vkAllocateMemory(device, &alloc, nullptr, &s.backing) != VK_SUCCESS) return false;
        if (vkBindBufferMemory(device, s.source, s.backing, 0) != VK_SUCCESS) return false;
        if (Mapped && vkMapMemory(device,s.backing,0,bc.size,0,&s.mapped)!=VK_SUCCESS) return false;
        VkCommandBufferAllocateInfo ca{};
        ca.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        ca.commandPool = pool;
        ca.commandBufferCount = 1;
        if (vkAllocateCommandBuffers(device, &ca, &s.cmd) != VK_SUCCESS) return false;
        VkFenceCreateInfo fc{};
        fc.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        if (vkCreateFence(device, &fc, nullptr, &s.done) != VK_SUCCESS) return false;
        VkSemaphoreCreateInfo sc{};
        sc.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        if (vkCreateSemaphore(device, &sc, nullptr, &s.reuse) != VK_SUCCESS) return false;
        VkExportSemaphoreCreateInfo ex{};
        ex.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO;
        ex.handleTypes = type;
        sc.pNext = &ex;
        if (vkCreateSemaphore(device, &sc, nullptr, &s.ready) != VK_SUCCESS) return false;
        return true;
    }

    using Writer = void (*)(uint32_t*, size_t, const void*);
    bool upload(Image& s, const void* pixels, int& fd, Writer write) {
        if (!device && !init()) return false;
        if (!s.buffer && !attach(s)) return false;
        int last = s.sampled;
        if (s.used) {
            if (vkWaitForFences(device, 1, &s.done, VK_TRUE, 14000000) != VK_SUCCESS) return false;
            if (vkResetFences(device, 1, &s.done) != VK_SUCCESS) return false;
        }
        if (last >= 0) {
            VkImportSemaphoreFdInfoKHR in{};
            in.sType = VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_FD_INFO_KHR;
            in.semaphore = s.reuse;
            in.flags = VK_SEMAPHORE_IMPORT_TEMPORARY_BIT;
            in.handleType = type;
            in.fd = last;
            pollfd done{last, POLLIN, 0};
            if (poll(&done, 1, 14) != 1 || done.revents != POLLIN) return false;
            if (import_fd(device, &in) != VK_SUCCESS) return false;
            s.sampled = -1; // ownership transferred to Vulkan
        }
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        if (vkBeginCommandBuffer(s.cmd, &begin) != VK_SUCCESS) return false;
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
        if constexpr (Mapped) {
            // The slot fence above covers prior reads. Queue submission makes
            // coherent host writes available to the transfer operation.
            if (write) write(static_cast<uint32_t*>(s.mapped), W*H, pixels);
            else std::memcpy(s.mapped,pixels,W*H*4);
        } else {
            // Vulkan limits each inline update to 64 KiB. Keep the tail aligned.
            constexpr uint32_t bytes = W * H * 4;
            for (uint32_t pos = 0; pos < bytes; pos += 65536)
                vkCmdUpdateBuffer(s.cmd, s.source, pos,
                    bytes - pos < 65536 ? bytes - pos : 65536,
                    static_cast<const uint8_t*>(pixels) + pos);
            VkMemoryBarrier filled{};
            filled.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
            filled.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            filled.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            vkCmdPipelineBarrier(s.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 0, 1, &filled, 0, nullptr, 0, nullptr);
        }
        VkBufferImageCopy region{};
        region.bufferRowLength = s.pitch;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {s.width, s.height, 1};
        vkCmdCopyBufferToImage(s.cmd, s.source, s.image, VK_IMAGE_LAYOUT_GENERAL, 1, &region);
        barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        std::swap(barrier.srcQueueFamilyIndex, barrier.dstQueueFamilyIndex);
        std::swap(barrier.srcAccessMask, barrier.dstAccessMask);
        vkCmdPipelineBarrier(s.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
        if (vkEndCommandBuffer(s.cmd) != VK_SUCCESS) return false;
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
        if (vkQueueSubmit(queue, 1, &info, s.done) != VK_SUCCESS) return false;
        s.used = true;
        VkSemaphoreGetFdInfoKHR get{};
        get.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR;
        get.semaphore = s.ready;
        get.handleType = type;
        if (export_fd(device, &get, &fd) != VK_SUCCESS) return false;
        pollfd signal{fd, POLLIN, 0};
        int n = poll(&signal, 1, 0);
        if (fd < -1 || n < 0 || (n > 0 && signal.revents != POLLIN)) return false;
        // Protect both new imports and unexpectedly early external signals.
        if (next < 4 || fd == -1 || n > 0) {
            VkResult r = vkWaitForFences(device, 1, &s.done, VK_TRUE, 2000000);
            if (r == VK_TIMEOUT) r = vkWaitForFences(device, 1, &s.done, VK_TRUE, 12000000);
            if (r != VK_SUCCESS) return false;
        }
        return true;
    }
 public:
    // Synchronous, serial producer only. The writer must fill all pixels
    // before returning and must not retain the pointer or reenter this pool.
    AHardwareBuffer* produce(const void* ctx, int& fd, Writer write) {
        static_assert(Mapped);
        return write ? prepareImpl(ctx,fd,write) : nullptr;
    }
    AHardwareBuffer* prepare(const void* pixels, int& fd) {
        return pixels ? prepareImpl(pixels,fd,nullptr) : nullptr;
    }
 private:
    AHardwareBuffer* prepareImpl(const void* pixels, int& fd, Writer write) {
        if (stopped) return nullptr;
        stopped = true;
        auto& src = images[next % 4];
        if (!upload(src, pixels, fd, write)) {
            if (src.sampled >= 0) close(src.sampled);
            src.sampled = -1;
            if (fd >= 0) close(fd);
            fd = -1;
            return nullptr;
        }
        return src.buffer;
    }
 public:
    static void complete(void* ctx, int fence) {
        auto self = static_cast<SizedUpload*>(ctx);
        self->images[self->next++ % 4].sampled = fence;
        self->stopped = false;
    }
};

using GuestUpload = SizedUpload<32, 8>;
