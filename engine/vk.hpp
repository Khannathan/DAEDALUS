#pragma once
#include "scene.hpp"
#include "shaders/shader_pack.hpp"
#define VK_NO_PROTOTYPES
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#define VK_USE_PLATFORM_WIN32_KHR
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include <vulkan/vulkan.h>
#include <cstring>
#include <memory>
#include <iostream>
#include <chrono>
namespace view {
// clang-format off
#define VIEW_FUNCS(X) \
    X(CreateInstance) \
    X(DestroyInstance) \
    X(EnumeratePhysicalDevices) \
    X(GetPhysicalDeviceProperties) \
    X(GetPhysicalDeviceMemoryProperties) \
    X(GetPhysicalDeviceQueueFamilyProperties) \
    X(GetPhysicalDeviceFormatProperties) \
    X(CreateDevice) \
    X(DestroyDevice) \
    X(GetDeviceQueue) \
    X(DeviceWaitIdle) \
    X(QueueSubmit) \
    X(QueueWaitIdle) \
    X(CreateBuffer) \
    X(GetBufferMemoryRequirements) \
    X(AllocateMemory) \
    X(BindBufferMemory) \
    X(DestroyBuffer) \
    X(FreeMemory) \
    X(MapMemory) \
    X(UnmapMemory) \
    X(CreateImage) \
    X(GetImageMemoryRequirements) \
    X(BindImageMemory) \
    X(CreateImageView) \
    X(DestroyImageView) \
    X(DestroyImage) \
    X(CreateRenderPass) \
    X(DestroyRenderPass) \
    X(CreateFramebuffer) \
    X(DestroyFramebuffer) \
    X(CreateShaderModule) \
    X(DestroyShaderModule) \
    X(CreatePipelineLayout) \
    X(DestroyPipelineLayout) \
    X(CreateGraphicsPipelines) \
    X(DestroyPipeline) \
    X(CreateSampler) \
    X(DestroySampler) \
    X(CreateDescriptorSetLayout) \
    X(DestroyDescriptorSetLayout) \
    X(CreateDescriptorPool) \
    X(DestroyDescriptorPool) \
    X(AllocateDescriptorSets) \
    X(UpdateDescriptorSets) \
    X(CreateCommandPool) \
    X(DestroyCommandPool) \
    X(AllocateCommandBuffers) \
    X(BeginCommandBuffer) \
    X(EndCommandBuffer) \
    X(ResetCommandBuffer) \
    X(CmdBeginRenderPass) \
    X(CmdEndRenderPass) \
    X(CmdSetViewport) \
    X(CmdSetScissor) \
    X(CmdBindVertexBuffers) \
    X(CmdBindPipeline) \
    X(CmdBindDescriptorSets) \
    X(CmdPushConstants) \
    X(CmdDraw) \
    X(CmdCopyImageToBuffer) \
    X(CmdPipelineBarrier) \
    X(CmdBlitImage) \
    X(CreateSemaphore) \
    X(DestroySemaphore)
// clang-format on
#ifdef _WIN32
// clang-format off
#define VIEW_WSI(X) \
    X(CreateWin32SurfaceKHR) \
    X(DestroySurfaceKHR) \
    X(GetPhysicalDeviceSurfaceSupportKHR) \
    X(GetPhysicalDeviceSurfaceCapabilitiesKHR) \
    X(GetPhysicalDeviceSurfaceFormatsKHR) \
    X(CreateSwapchainKHR) \
    X(DestroySwapchainKHR) \
    X(GetSwapchainImagesKHR) \
    X(AcquireNextImageKHR) \
    X(QueuePresentKHR)
// clang-format on
#else
#define VIEW_WSI(X)
#endif
inline void vkcheck(VkResult result, const char *where) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(string(where) + " failed / Vulkan " + std::to_string(result));
}
#define VKTRY(call) vkcheck(call, #call)
struct Api {
#ifdef _WIN32
    HMODULE module = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    void *symbol(const char *name) { return reinterpret_cast<void *>(GetProcAddress(module, name)); }
    ~Api() {
        if (module)
            FreeLibrary(module);
    }
#else
    void *module = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    void *symbol(const char *name) { return dlsym(module, name); }
    ~Api() {
        if (module)
            dlclose(module);
    }
#endif
#define FN(f) PFN_vk##f vk##f = nullptr;
    VIEW_FUNCS(FN)
    VIEW_WSI(FN)
#undef FN
    void load(bool display) {
        check(module, "Vulkan loader missing. Install the graphics driver for your GPU, then retry.");
#define FN(f)                                                                                           \
    vk##f = reinterpret_cast<PFN_vk##f>(symbol("vk" #f));                                               \
    check(vk##f != nullptr, "Missing vk" #f);
        VIEW_FUNCS(FN)
        if (display) {
            VIEW_WSI(FN)
        }
#undef FN
    }
};
#undef VIEW_FUNCS
#undef VIEW_WSI
struct Buffer {
    VkBuffer id{};
    VkDeviceMemory mem{};
};
struct Image {
    VkImage id{};
    VkDeviceMemory mem{};
    VkImageView view{};
};
struct Renderer : Api {
    VkInstance inst{};
    VkPhysicalDevice gpu{};
    VkPhysicalDeviceProperties props{};
    VkPhysicalDeviceMemoryProperties memory{};
    VkDevice dev{};
    uint32_t family = 0;
    VkQueue queue{};
    VkCommandPool pool{};
    VkCommandBuffer cmd{};
    VkDescriptorSetLayout dsLayout{};
    VkDescriptorPool dsPool{};
    VkDescriptorSet descriptor{};
    VkSampler sampler{};
    VkPipelineLayout layout{};
    VkRenderPass lit{}, shadow{};
    VkFramebuffer frame{}, sunMap{};
    VkPipeline pipeline{}, shadowPipe{}, handlePipe{};
    Image depth, msaa, color, map;
    Buffer vertices, readback, instances, handles;
    std::map<string, Section> parts;
    vector<Draw> objects;
    void setScene(const Scene &s) {
        auto items = Mesh::assemble(s, parts);
        uint32_t total = 0;
        vector<Instance> data;
        for (auto &item : items) {
            data.push_back(item.instance);
            total += item.part.count;
        }
        void *dst;
        const auto bytes = data.size() * sizeof(Instance);
        // Each render waits for completion. The buffer is idle between frames.
        VKTRY(vkMapMemory(dev, instances.mem, 0, bytes, 0, &dst));
        std::memcpy(dst, data.data(), bytes);
        vkUnmapMemory(dev, instances.mem);
        vertexCount = total;
        objects = std::move(items);
    }
    VkFormat rgba = VK_FORMAT_R8G8B8A8_UNORM, depthFmt = VK_FORMAT_D32_SFLOAT;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    VkExtent2D size{};
    uint32_t vertexCount{};
#ifdef _WIN32
    VkSurfaceKHR surface{};
    VkSwapchainKHR swap{};
    vector<VkImage> present;
    VkSemaphore acquired{}, ready{};
    bool stale = false;
#endif
    Renderer() = default;
    Renderer(const Renderer &) = delete;
    void open(const Mesh &mesh, void *window = nullptr) {
        load(window != nullptr);
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "DAEDALUS / Meridian";
        app.apiVersion = VK_API_VERSION_1_0;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo = &app;
#ifdef _WIN32
        const char *exts[] = {"VK_KHR_surface", "VK_KHR_win32_surface"};
        if (window) {
            ci.enabledExtensionCount = 2;
            ci.ppEnabledExtensionNames = exts;
        }
#endif
        VKTRY(vkCreateInstance(&ci, nullptr, &inst));
#ifdef _WIN32
        if (window) {
            VkWin32SurfaceCreateInfoKHR info{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
            info.hwnd = HWND(window);
            info.hinstance = GetModuleHandleW(nullptr);
            VKTRY(vkCreateWin32SurfaceKHR(inst, &info, nullptr, &surface));
        }
#endif
        uint32_t count = 0;
        VKTRY(vkEnumeratePhysicalDevices(inst, &count, nullptr));
        check(count, "No Vulkan device detected.");
        vector<VkPhysicalDevice> all(count);
        VKTRY(vkEnumeratePhysicalDevices(inst, &count, all.data()));
        int best = -1;
        for (auto device : all) {
            VkPhysicalDeviceProperties pr;
            vkGetPhysicalDeviceProperties(device, &pr);
            auto score = pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? 4
                         : pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 3
                                                                                   : 1;
            uint32_t n = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(device, &n, nullptr);
            vector<VkQueueFamilyProperties> families(n);
            vkGetPhysicalDeviceQueueFamilyProperties(device, &n, families.data());
            for (uint32_t j = 0; j < n && score > best; ++j) {
                if (!(families[j].queueFlags & VK_QUEUE_GRAPHICS_BIT))
                    continue;
#ifdef _WIN32
                if (surface) {
                    VkBool32 ok = false;
                    VKTRY(vkGetPhysicalDeviceSurfaceSupportKHR(device, j, surface, &ok));
                    if (!ok)
                        continue;
                }
#endif
                gpu = device;
                family = j;
                props = pr;
                best = score;
            }
        }
        check(gpu, "No graphics queue available for this window.");
        vkGetPhysicalDeviceMemoryProperties(gpu, &memory);
        auto flags =
            props.limits.framebufferColorSampleCounts & props.limits.framebufferDepthSampleCounts;
        if (flags & VK_SAMPLE_COUNT_4_BIT)
            samples = VK_SAMPLE_COUNT_4_BIT;
        VkFormatProperties df;
        vkGetPhysicalDeviceFormatProperties(gpu, depthFmt, &df);
        if (!(df.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) ||
            !(df.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT))
            depthFmt = VK_FORMAT_D16_UNORM;
        float priority = 1;
        VkDeviceQueueCreateInfo qc{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qc.queueFamilyIndex = family;
        qc.pQueuePriorities = &priority;
        qc.queueCount = 1;
        VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        dc.pQueueCreateInfos = &qc;
        dc.queueCreateInfoCount = 1;
#ifdef _WIN32
        const char *swapExt = "VK_KHR_swapchain";
        if (surface) {
            dc.ppEnabledExtensionNames = &swapExt;
            dc.enabledExtensionCount = 1;
        }
#endif
        VKTRY(vkCreateDevice(gpu, &dc, nullptr, &dev));
        vkGetDeviceQueue(dev, family, 0, &queue);
        VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pc.queueFamilyIndex = family;
        pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        VKTRY(vkCreateCommandPool(dev, &pc, nullptr, &pool));
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = pool;
        ai.commandBufferCount = 1;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        VKTRY(vkAllocateCommandBuffers(dev, &ai, &cmd));
        parts = mesh.sections;
        buffer(instances, (entityLimit + 1) * sizeof(Instance), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        setScene(Scene::meridian());
        size_t bytes = sizeof(Vertex) * mesh.v.size();
        buffer(vertices, bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        void *dst;
        VKTRY(vkMapMemory(dev, vertices.mem, 0, bytes, 0, &dst));
        std::memcpy(dst, mesh.v.data(), bytes);
        vkUnmapMemory(dev, vertices.mem);
        image(map, {2048, 2048}, true, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_SAMPLED_BIT);
        setupDescriptors();
        passes();
        pipelines();
        framebuffer(sunMap, shadow, {2048, 2048}, {map.view});
#ifdef _WIN32
        if (surface) {
            VkSemaphoreCreateInfo sc{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            VKTRY(vkCreateSemaphore(dev, &sc, nullptr, &acquired));
            VKTRY(vkCreateSemaphore(dev, &sc, nullptr, &ready));
        }
#endif
    }
    void allocate(VkMemoryRequirements req, VkMemoryPropertyFlags bits, VkDeviceMemory &out) {
        for (uint32_t j = 0; j < memory.memoryTypeCount; j++) {
            if ((req.memoryTypeBits & (1u << j)) &&
                (memory.memoryTypes[j].propertyFlags & bits) == bits) {
                VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                a.allocationSize = req.size;
                a.memoryTypeIndex = j;
                VKTRY(vkAllocateMemory(dev, &a, nullptr, &out));
                return;
            }
        }
        throw std::runtime_error("No compatible Vulkan memory type");
    }
    void buffer(Buffer &b, size_t bytes, VkBufferUsageFlags usage) {
        VkBufferCreateInfo a{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        a.size = bytes;
        a.usage = usage;
        VKTRY(vkCreateBuffer(dev, &a, nullptr, &b.id));
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(dev, b.id, &req);
        allocate(req, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, b.mem);
        VKTRY(vkBindBufferMemory(dev, b.id, b.mem, 0));
    }
    void image(Image &target, VkExtent2D dims, bool z, VkSampleCountFlagBits count,
               VkImageUsageFlags usage = 0) {
        VkImageCreateInfo i{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        i.imageType = VK_IMAGE_TYPE_2D;
        i.format = z ? depthFmt : rgba;
        i.extent = {dims.width, dims.height, 1};
        i.mipLevels = 1;
        i.arrayLayers = 1;
        i.samples = count;
        i.usage = usage | (z ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT
                             : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        VKTRY(vkCreateImage(dev, &i, nullptr, &target.id));
        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(dev, target.id, &req);
        allocate(req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, target.mem);
        VKTRY(vkBindImageMemory(dev, target.id, target.mem, 0));
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = target.id;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = i.format;
        vi.subresourceRange = {z ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VKTRY(vkCreateImageView(dev, &vi, nullptr, &target.view));
    }
    void setupDescriptors() {
        VkDescriptorSetLayoutBinding bindings[] = {
            {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
        VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        li.bindingCount = 2;
        li.pBindings = bindings;
        VKTRY(vkCreateDescriptorSetLayout(dev, &li, nullptr, &dsLayout));
        VkDescriptorPoolSize counts[] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1},
                                         {VK_DESCRIPTOR_TYPE_SAMPLER, 1}};
        VkDescriptorPoolCreateInfo di{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        di.maxSets = 1;
        di.poolSizeCount = 2;
        di.pPoolSizes = counts;
        VKTRY(vkCreateDescriptorPool(dev, &di, nullptr, &dsPool));
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = dsPool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &dsLayout;
        VKTRY(vkAllocateDescriptorSets(dev, &ai, &descriptor));
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        VKTRY(vkCreateSampler(dev, &si, nullptr, &sampler));
        VkDescriptorImageInfo info[] = {
            {VK_NULL_HANDLE, map.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL},
            {sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED}};
        VkWriteDescriptorSet writes[2]{};
        for (int j = 0; j < 2; j++) {
            auto &w = writes[j];
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = descriptor;
            w.dstBinding = j;
            w.descriptorCount = 1;
            w.descriptorType = counts[j].type;
            w.pImageInfo = &info[j];
        }
        vkUpdateDescriptorSets(dev, 2, writes, 0, nullptr);
        VkPushConstantRange r{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                              sizeof(Push)};
        VkPipelineLayoutCreateInfo l{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        l.setLayoutCount = 1;
        l.pSetLayouts = &dsLayout;
        l.pushConstantRangeCount = 1;
        l.pPushConstantRanges = &r;
        VKTRY(vkCreatePipelineLayout(dev, &l, nullptr, &layout));
    }
    void passes() {
        for (int light : {1, 0}) {
            VkAttachmentDescription a[3]{};
            for (int i = 0; i < 3; i++) {
                auto &d = a[i];
                d.format = i ? rgba : depthFmt;
                d.samples = i == 2 || light ? VK_SAMPLE_COUNT_1_BIT : samples;
                d.loadOp = i == 2 ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : VK_ATTACHMENT_LOAD_OP_CLEAR;
                d.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
                d.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
                d.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
                d.finalLayout = i ? (i == 2 || samples == VK_SAMPLE_COUNT_1_BIT
                                         ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
                                         : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL)
                                  : (light ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL
                                           : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
            }
            VkAttachmentReference z{0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL},
                c{1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},
                resolve{2, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
            VkSubpassDescription sub{};
            sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
            sub.pDepthStencilAttachment = &z;
            if (!light) {
                sub.colorAttachmentCount = 1;
                sub.pColorAttachments = &c;
                if (samples != VK_SAMPLE_COUNT_1_BIT)
                    sub.pResolveAttachments = &resolve;
            }
            VkSubpassDependency dep{};
            dep.srcSubpass = 0;
            dep.dstSubpass = VK_SUBPASS_EXTERNAL;
            dep.srcStageMask = light ? VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                                           VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT
                                     : VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            dep.srcAccessMask = light ? VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT
                                      : VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            dep.dstStageMask =
                light ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TRANSFER_BIT;
            dep.dstAccessMask = light ? VK_ACCESS_SHADER_READ_BIT : VK_ACCESS_TRANSFER_READ_BIT;
            VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
            rp.attachmentCount = light ? 1 : samples == VK_SAMPLE_COUNT_1_BIT ? 2 : 3;
            rp.pAttachments = a;
            rp.subpassCount = 1;
            rp.pSubpasses = &sub;
            rp.dependencyCount = 1;
            rp.pDependencies = &dep;
            VKTRY(vkCreateRenderPass(dev, &rp, nullptr, light ? &shadow : &lit));
        }
    }
    void framebuffer(VkFramebuffer &f, VkRenderPass pass, VkExtent2D dims, vector<VkImageView> views) {
        VkFramebufferCreateInfo ci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        ci.renderPass = pass;
        ci.attachmentCount = uint32_t(views.size());
        ci.pAttachments = views.data();
        ci.width = dims.width;
        ci.height = dims.height;
        ci.layers = 1;
        VKTRY(vkCreateFramebuffer(dev, &ci, nullptr, &f));
    }
    void pipelines() {
        auto build = [&](auto &vs, const char *entry, bool light, bool overlay = false) {
            VkPipelineShaderStageCreateInfo stage[2]{};
            auto shader = [&](int j, auto &data, const char *name) {
                VkShaderModuleCreateInfo m{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
                m.codeSize = sizeof(data);
                m.pCode = data;
                stage[j].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
                stage[j].stage = j ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
                stage[j].pName = name;
                VKTRY(vkCreateShaderModule(dev, &m, nullptr, &stage[j].module));
            };
            shader(0, vs, entry);
            if (overlay)
                shader(1, handlePS, "handlePS");
            else if (!light)
                shader(1, scenePS, "scenePS");
            VkVertexInputBindingDescription bindings[] = {
                {0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX},
                {1, sizeof(Instance), VK_VERTEX_INPUT_RATE_INSTANCE}};
            VkVertexInputAttributeDescription attr[] = {
                {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},     {3, 0, VK_FORMAT_R32_SFLOAT, 28},
                {4, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0},  {5, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 16},
                {6, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 32}, {7, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 48},
                {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12},    {2, 0, VK_FORMAT_R8G8B8A8_UNORM, 24}};
            VkPipelineVertexInputStateCreateInfo vi{
                VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
            vi.vertexBindingDescriptionCount = 2;
            vi.pVertexBindingDescriptions = bindings;
            vi.vertexAttributeDescriptionCount = light ? 6 : 8;
            vi.pVertexAttributeDescriptions = attr;
            if (overlay) {
                attr[1] = attr[7];
                vi.vertexAttributeDescriptionCount = 2;
                vi.vertexBindingDescriptionCount = 1;
            }
            VkPipelineInputAssemblyStateCreateInfo input{
                VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
            input.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            VkPipelineViewportStateCreateInfo viewport{
                VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
            viewport.viewportCount = viewport.scissorCount = 1;
            VkPipelineRasterizationStateCreateInfo r{
                VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
            r.lineWidth = 1;
            VkPipelineMultisampleStateCreateInfo ms{
                VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
            ms.rasterizationSamples = light ? VK_SAMPLE_COUNT_1_BIT : samples;
            VkPipelineDepthStencilStateCreateInfo depthState{
                VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
            depthState.depthTestEnable = depthState.depthWriteEnable = overlay ? VK_FALSE : VK_TRUE;
            depthState.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
            VkPipelineColorBlendAttachmentState colorWrite{};
            colorWrite.colorWriteMask = 15;
            VkPipelineColorBlendStateCreateInfo blend{
                VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
            if (!light) {
                blend.attachmentCount = 1;
                blend.pAttachments = &colorWrite;
            }
            VkDynamicState dynamic[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
            VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
            dyn.dynamicStateCount = 2;
            dyn.pDynamicStates = dynamic;
            VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
            ci.layout = layout;
            ci.renderPass = light ? shadow : lit;
            ci.stageCount = light ? 1 : 2;
            ci.pStages = stage;
            ci.pVertexInputState = &vi;
            ci.pInputAssemblyState = &input;
            ci.pViewportState = &viewport;
            ci.pRasterizationState = &r;
            ci.pMultisampleState = &ms;
            ci.pDepthStencilState = &depthState;
            ci.pColorBlendState = &blend;
            ci.pDynamicState = &dyn;
            auto result = vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &ci, nullptr,
                                                    overlay ? &handlePipe
                                                    : light ? &shadowPipe
                                                            : &pipeline);
            for (auto &s : stage)
                if (s.module)
                    vkDestroyShaderModule(dev, s.module, nullptr);
            VKTRY(result);
        };
        build(shadowVS, "shadowVS", true);
        build(sceneVS, "sceneVS", false);
        build(handleVS, "handleVS", false, true);
    }
    void release(Image &a) {
        vkDestroyImageView(dev, a.view, nullptr);
        vkDestroyImage(dev, a.id, nullptr);
        vkFreeMemory(dev, a.mem, nullptr);
        a = {};
    }
    void release(Buffer &b) {
        vkDestroyBuffer(dev, b.id, nullptr);
        vkFreeMemory(dev, b.mem, nullptr);
        b = {};
    }
    void clearTargets() {
        vkDestroyFramebuffer(dev, frame, nullptr);
        frame = {};
        release(depth);
        release(color);
        release(msaa);
        release(readback);
#ifdef _WIN32
        if (swap)
            vkDestroySwapchainKHR(dev, swap, nullptr);
        swap = {};
        present.clear();
#endif
    }
    ~Renderer() {
        if (dev) {
            vkDeviceWaitIdle(dev);
            clearTargets();
#ifdef _WIN32
            vkDestroySemaphore(dev, acquired, nullptr);
            vkDestroySemaphore(dev, ready, nullptr);
#endif
            vkDestroyCommandPool(dev, pool, nullptr);
            vkDestroyPipeline(dev, handlePipe, nullptr);
            vkDestroyPipeline(dev, pipeline, nullptr);
            vkDestroyPipeline(dev, shadowPipe, nullptr);
            vkDestroyPipelineLayout(dev, layout, nullptr);
            vkDestroyDescriptorPool(dev, dsPool, nullptr);
            vkDestroySampler(dev, sampler, nullptr);
            vkDestroyDescriptorSetLayout(dev, dsLayout, nullptr);
            vkDestroyFramebuffer(dev, sunMap, nullptr);
            vkDestroyRenderPass(dev, shadow, nullptr);
            vkDestroyRenderPass(dev, lit, nullptr);
            release(map);
            release(handles);
            release(vertices);
            release(instances);
            vkDestroyDevice(dev, nullptr);
        }
#ifdef _WIN32
        if (surface)
            vkDestroySurfaceKHR(inst, surface, nullptr);
#endif
        if (inst)
            vkDestroyInstance(inst, nullptr);
    }
    void resize(uint32_t w, uint32_t h) {
        check(w && h && w <= 8192 && h <= 8192, "Invalid view size");
        VKTRY(vkDeviceWaitIdle(dev));
        clearTargets();
        size = {w, h};
#ifdef _WIN32
        if (surface) {
            stale = false;
            VkSurfaceCapabilitiesKHR caps;
            VKTRY(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &caps));
            if (caps.currentExtent.width != UINT32_MAX)
                size = caps.currentExtent;
            if (!size.width || !size.height) {
                stale = true;
                return;
            }
            check(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                  "Display lacks Vulkan transfer support.");
            uint32_t n;
            VKTRY(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &n, nullptr));
            vector<VkSurfaceFormatKHR> formats(n);
            VKTRY(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &n, formats.data()));
            auto fmt = std::find_if(formats.begin(), formats.end(), [](auto f) {
                return f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM;
            });
            check(fmt != formats.end(), "No compatible 8-bit surface. Try standard dynamic range.");
            VkFormatProperties fp;
            vkGetPhysicalDeviceFormatProperties(gpu, fmt->format, &fp);
            check(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT,
                  "Vulkan display blit unavailable");
            VkSwapchainCreateInfoKHR si{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
            si.surface = surface;
            si.minImageCount = caps.minImageCount + 1;
            if (caps.maxImageCount)
                si.minImageCount = std::min(si.minImageCount, caps.maxImageCount);
            si.imageFormat = fmt->format;
            si.imageColorSpace = fmt->colorSpace;
            si.imageExtent = size;
            si.imageArrayLayers = 1;
            si.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            si.preTransform = caps.currentTransform;
            si.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
            si.presentMode = VK_PRESENT_MODE_FIFO_KHR;
            si.clipped = VK_TRUE;
            VKTRY(vkCreateSwapchainKHR(dev, &si, nullptr, &swap));
            VKTRY(vkGetSwapchainImagesKHR(dev, swap, &n, nullptr));
            present.resize(n);
            VKTRY(vkGetSwapchainImagesKHR(dev, swap, &n, present.data()));
        }
#endif
        image(color, size, false, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        image(depth, size, true, samples);
        if (samples != VK_SAMPLE_COUNT_1_BIT) {
            image(msaa, size, false, samples);
            framebuffer(frame, lit, size, {depth.view, msaa.view, color.view});
        } else
            framebuffer(frame, lit, size, {depth.view, color.view});
    }
    uint64_t presented = 0;
    struct Timing {
        double drawMs = 0, copyMs = 0;
    };
    vector<unsigned char> render(const State &s, bool capture, const vector<Vertex> &overlay = {},
                                 Timing *profile = nullptr) {
        using Clock = std::chrono::steady_clock;
        auto start = Clock::now(), rendered = start;
        if (profile) {
            check(capture, "Profiling needs capture");
#ifdef _WIN32
            check(!swap, "Use an offscreen renderer for split profiling");
#endif
        }
        uint32_t index = 0;
#ifdef _WIN32
        if (swap) {
            auto r = vkAcquireNextImageKHR(dev, swap, 500000000, acquired, VK_NULL_HANDLE, &index);
            if (r == VK_ERROR_OUT_OF_DATE_KHR) {
                stale = true;
                return {};
            }
            if (r == VK_TIMEOUT || r == VK_NOT_READY)
                return {};
            if (r == VK_SUBOPTIMAL_KHR)
                stale = true;
            else
                VKTRY(r);
        }
#endif
        const size_t bytes = size_t(size.width) * size.height * 4;
        if (capture && !readback.id)
            buffer(readback, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        if (!overlay.empty()) {
            constexpr size_t capacity = entityLimit * 96 + 8192;
            check(overlay.size() <= capacity, "Too many editor vertices");
            if (!handles.id)
                buffer(handles, capacity * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            void *dst;
            auto n = sizeof(Vertex) * overlay.size();
            VKTRY(vkMapMemory(dev, handles.mem, 0, n, 0, &dst));
            std::memcpy(dst, overlay.data(), n);
            vkUnmapMemory(dev, handles.mem);
        }
        auto p = constants(s, size.width, size.height);
        VKTRY(vkResetCommandBuffer(cmd, 0));
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VKTRY(vkBeginCommandBuffer(cmd, &bi));
        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &vertices.id, &offset);
        vkCmdBindVertexBuffers(cmd, 1, 1, &instances.id, &offset);
        for (int light : {1, 0}) {
            VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
            rp.renderPass = light ? shadow : lit;
            rp.framebuffer = light ? sunMap : frame;
            auto dims = light ? VkExtent2D{2048, 2048} : size;
            rp.renderArea.extent = dims;
            VkClearValue clears[2]{};
            clears[0].depthStencil = {1, 0};
            rp.pClearValues = clears;
            rp.clearValueCount = light ? 1 : 2;
            vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, light ? shadowPipe : pipeline);
            VkViewport vp{0, 0, float(dims.width), float(dims.height), 0, 1};
            vkCmdSetViewport(cmd, 0, 1, &vp);
            vkCmdSetScissor(cmd, 0, 1, &rp.renderArea);
            vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                               sizeof(p), &p);
            if (!light)
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &descriptor,
                                        0, nullptr);
            // Merge consecutive instances without changing depth or draw order.
            for (uint32_t i = 0; i < objects.size();) {
                auto &section = objects[i].part;
                auto end = i + 1;
                while (end < objects.size() && objects[end].part.start == section.start)
                    ++end;
                if (!light || section.shadow)
                    vkCmdDraw(cmd, section.count, end - i, section.start, i);
                i = end;
            }
            if (!light && !overlay.empty()) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, handlePipe);
                vkCmdBindVertexBuffers(cmd, 0, 1, &handles.id, &offset);
                vkCmdDraw(cmd, uint32_t(overlay.size()), 1, 0, 0);
            }
            vkCmdEndRenderPass(cmd);
        }
        VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        sub.commandBufferCount = 1;
        sub.pCommandBuffers = &cmd;
        if (profile) {
            // Only the diagnostic path uses a separate submission and wait for each phase.
            VKTRY(vkEndCommandBuffer(cmd));
            VKTRY(vkQueueSubmit(queue, 1, &sub, VK_NULL_HANDLE));
            VKTRY(vkQueueWaitIdle(queue));
            rendered = Clock::now();
            VKTRY(vkResetCommandBuffer(cmd, 0));
            VKTRY(vkBeginCommandBuffer(cmd, &bi));
            VkMemoryBarrier visible{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            visible.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            visible.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &visible, 0, nullptr, 0, nullptr);
        }
        if (capture) {
            VkBufferImageCopy copy{};
            copy.imageExtent = {size.width, size.height, 1};
            copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            vkCmdCopyImageToBuffer(cmd, color.id, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.id, 1,
                                   &copy);
            VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1,
                                 &mb, 0, nullptr, 0, nullptr);
        }
#ifdef _WIN32
        VkPipelineStageFlags wait = VK_PIPELINE_STAGE_TRANSFER_BIT;
        if (swap) {
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = present[index];
            b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 0, 0, nullptr, 0, nullptr, 1, &b);
            VkImageBlit area{};
            area.srcSubresource = area.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            area.srcOffsets[1] = area.dstOffsets[1] = {int32_t(size.width), int32_t(size.height), 1};
            vkCmdBlitImage(cmd, color.id, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b.image, b.newLayout, 1,
                           &area, VK_FILTER_NEAREST);
            b.oldLayout = b.newLayout;
            b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            b.srcAccessMask = b.dstAccessMask;
            b.dstAccessMask = 0;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            sub.waitSemaphoreCount = 1;
            sub.pWaitSemaphores = &acquired;
            sub.pWaitDstStageMask = &wait;
            sub.signalSemaphoreCount = 1;
            sub.pSignalSemaphores = &ready;
        }
#endif
        VKTRY(vkEndCommandBuffer(cmd));
        VKTRY(vkQueueSubmit(queue, 1, &sub, VK_NULL_HANDLE));
#ifdef _WIN32
        if (swap) {
            VkPresentInfoKHR presentInfo{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
            presentInfo.waitSemaphoreCount = 1;
            presentInfo.pWaitSemaphores = &ready;
            presentInfo.swapchainCount = 1;
            presentInfo.pSwapchains = &swap;
            presentInfo.pImageIndices = &index;
            auto r = vkQueuePresentKHR(queue, &presentInfo);
            if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR)
                ++presented;
            if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR)
                stale = true;
            else
                VKTRY(r);
        }
#endif
        VKTRY(vkQueueWaitIdle(queue));
        vector<unsigned char> pixels;
        if (capture) {
            pixels.resize(bytes);
            void *src;
            VKTRY(vkMapMemory(dev, readback.mem, 0, bytes, 0, &src));
            std::memcpy(pixels.data(), src, bytes);
            vkUnmapMemory(dev, readback.mem);
        }
        if (profile) {
            profile->drawMs = std::chrono::duration<double, std::milli>(rendered - start).count();
            profile->copyMs = std::chrono::duration<double, std::milli>(Clock::now() - rendered).count();
        }
        return pixels;
    }
};
#undef VKTRY
} // namespace view
