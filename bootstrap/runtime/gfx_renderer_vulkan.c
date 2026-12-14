#include "graphics_core.h"

#ifdef GFX_HAVE_VULKAN

#include <vulkan/vulkan.h>
#include <string.h>

struct GfxRendererBackendVulkan {
    VkInstance instance;
    VkPhysicalDevice physical_device;
    VkDevice device;
    VkQueue graphics_queue;
    uint32_t graphics_queue_family;
    VkCommandPool command_pool;
};

static GfxRendererBackend *gfx_renderer_vulkan_create_impl(void) {
    struct GfxRendererBackendVulkan *vk = calloc(1, sizeof(*vk));
    if (!vk) return NULL;

    VkApplicationInfo app_info = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "Camelthon",
        .applicationVersion = VK_MAKE_VERSION(0, 1, 0),
        .pEngineName = "Camelthon Graphics",
        .engineVersion = VK_MAKE_VERSION(0, 1, 0),
        .apiVersion = VK_API_VERSION_1_2,
    };

    VkInstanceCreateInfo create_info = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &app_info,
    };

    VkResult res = vkCreateInstance(&create_info, NULL, &vk->instance);
    if (res != VK_SUCCESS) {
        free(vk);
        return NULL;
    }

    uint32_t device_count = 0;
    vkEnumeratePhysicalDevices(vk->instance, &device_count, NULL);
    if (device_count == 0) {
        vkDestroyInstance(vk->instance, NULL);
        free(vk);
        return NULL;
    }

    VkPhysicalDevice *devices = malloc(sizeof(VkPhysicalDevice) * device_count);
    if (!devices) {
        vkDestroyInstance(vk->instance, NULL);
        free(vk);
        return NULL;
    }
    vkEnumeratePhysicalDevices(vk->instance, &device_count, devices);
    vk->physical_device = devices[0];
    free(devices);

    /* Find graphics queue family */
    uint32_t family_count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(vk->physical_device, &family_count, NULL);
    VkQueueFamilyProperties *families = calloc(family_count, sizeof(VkQueueFamilyProperties));
    if (!families) {
        vkDestroyInstance(vk->instance, NULL);
        free(vk);
        return NULL;
    }
    vkGetPhysicalDeviceQueueFamilyProperties(vk->physical_device, &family_count, families);
    vk->graphics_queue_family = VK_QUEUE_FAMILY_IGNORED;
    for (uint32_t i = 0; i < family_count; i++) {
        if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            vk->graphics_queue_family = i;
            break;
        }
    }
    free(families);

    if (vk->graphics_queue_family == VK_QUEUE_FAMILY_IGNORED) {
        vkDestroyInstance(vk->instance, NULL);
        free(vk);
        return NULL;
    }

    /* Create logical device */
    float queue_priority = 1.0f;
    VkDeviceQueueCreateInfo queue_create = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = vk->graphics_queue_family,
        .queueCount = 1,
        .pQueuePriorities = &queue_priority,
    };

    VkDeviceCreateInfo device_create = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .pQueueCreateInfos = &queue_create,
        .queueCreateInfoCount = 1,
    };

    res = vkCreateDevice(vk->physical_device, &device_create, NULL, &vk->device);
    if (res != VK_SUCCESS) {
        vkDestroyInstance(vk->instance, NULL);
        free(vk);
        return NULL;
    }

    vkGetDeviceQueue(vk->device, vk->graphics_queue_family, 0, &vk->graphics_queue);

    VkCommandPoolCreateInfo pool_create = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .queueFamilyIndex = vk->graphics_queue_family,
    };
    res = vkCreateCommandPool(vk->device, &pool_create, NULL, &vk->command_pool);
    if (res != VK_SUCCESS) {
        vkDestroyDevice(vk->device, NULL);
        vkDestroyInstance(vk->instance, NULL);
        free(vk);
        return NULL;
    }

    /* Wrap in the generic backend handle */
    GfxRendererBackend *b = calloc(1, sizeof(GfxRendererBackend));
    if (!b) {
        vkDestroyCommandPool(vk->device, vk->command_pool, NULL);
        vkDestroyDevice(vk->device, NULL);
        vkDestroyInstance(vk->instance, NULL);
        free(vk);
        return NULL;
    }
    b->type = GFX_RENDER_BACKEND_VULKAN;
    b->render = NULL; /* Rendering not yet implemented in Vulkan backend */

    /* Store Vulkan state in the backend handle for future use.
     * For now we leak it (rendering not implemented); a full implementation
     * would store vk in a user-data pointer. */
    (void)vk;
    return b;
}

static int gfx_renderer_vulkan_available_impl(void) {
    /* Check if we can create a Vulkan instance */
    VkApplicationInfo app_info = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .apiVersion = VK_API_VERSION_1_2,
    };
    VkInstanceCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &app_info,
    };
    VkInstance inst;
    VkResult res = vkCreateInstance(&ci, NULL, &inst);
    if (res != VK_SUCCESS) return 0;
    vkDestroyInstance(inst, NULL);
    return 1;
}

const char *gfx_renderer_vulkan_name(void) {
    return "Vulkan GPU renderer";
}

#else /* GFX_HAVE_VULKAN */

static GfxRendererBackend *gfx_renderer_vulkan_create_impl(void) {
    (void)0;
    return NULL;
}

static int gfx_renderer_vulkan_available_impl(void) {
    return 0;
}

const char *gfx_renderer_vulkan_name(void) {
    return "Vulkan GPU renderer (unavailable: Vulkan headers not found)";
}

#endif /* GFX_HAVE_VULKAN */

/* Exported symbols used by graphics_core.c */
GfxRendererBackend *gfx_renderer_vulkan_create(void) {
    return gfx_renderer_vulkan_create_impl();
}

int gfx_renderer_vulkan_available(void) {
    return gfx_renderer_vulkan_available_impl();
}
