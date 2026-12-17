#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

typedef PFN_vkVoidFunction (*PFN_GIPA)(VkInstance, const char *);
static int has_ext(const VkExtensionProperties *p, uint32_t n, const char *name) {
  for (uint32_t i = 0; i < n; ++i)
    if (strcmp(p[i].extensionName, name) == 0) return 1;
  return 0;
}
static void report(const char *name, int ok) {
  printf("%-38s %s\n", name, ok ? "PASS" : "FAIL");
}
#define GET_I(fn, name) do { *(void **)(&(fn)) = (void *)gipa(instance, name); \
  if (!(fn)) { fprintf(stderr, "Missing instance entrypoint: %s\n", name); goto done; } } while (0)
#define GET_D(fn, name) do { *(void **)(&(fn)) = (void *)gdpa(device, name); \
  if (!(fn)) { fprintf(stderr, "Missing device entrypoint: %s\n", name); goto done; } } while (0)

static int present_surface(PFN_GIPA gipa, VkInstance instance,
                           VkPhysicalDevice gpu, VkSurfaceKHR surface) {
  VkResult r;
  VkDevice device = VK_NULL_HANDLE;
  VkSwapchainKHR swapchain = VK_NULL_HANDLE;
  VkCommandPool pool = VK_NULL_HANDLE;
  VkSemaphore acquired = VK_NULL_HANDLE, rendered = VK_NULL_HANDLE;
  VkImage *images = NULL;
  VkSurfaceFormatKHR *formats = NULL;
  VkPresentModeKHR *modes = NULL;
  VkExtensionProperties *dev_ext = NULL;
  int passed = 0;
  uint32_t n = 0, format_count = 0, mode_count = 0, image_count = 0;

  PFN_vkEnumerateDeviceExtensionProperties enum_dev =
    (PFN_vkEnumerateDeviceExtensionProperties)gipa(instance, "vkEnumerateDeviceExtensionProperties");
  PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR get_caps =
    (PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR)gipa(instance, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
  PFN_vkGetPhysicalDeviceSurfaceFormatsKHR get_formats =
    (PFN_vkGetPhysicalDeviceSurfaceFormatsKHR)gipa(instance, "vkGetPhysicalDeviceSurfaceFormatsKHR");
  PFN_vkGetPhysicalDeviceSurfacePresentModesKHR get_modes =
    (PFN_vkGetPhysicalDeviceSurfacePresentModesKHR)gipa(instance, "vkGetPhysicalDeviceSurfacePresentModesKHR");
  PFN_vkGetPhysicalDeviceQueueFamilyProperties get_queues =
    (PFN_vkGetPhysicalDeviceQueueFamilyProperties)gipa(instance, "vkGetPhysicalDeviceQueueFamilyProperties");
  PFN_vkGetPhysicalDeviceSurfaceSupportKHR get_present =
    (PFN_vkGetPhysicalDeviceSurfaceSupportKHR)gipa(instance, "vkGetPhysicalDeviceSurfaceSupportKHR");
  PFN_vkCreateDevice create_device =
    (PFN_vkCreateDevice)gipa(instance, "vkCreateDevice");
  PFN_vkGetDeviceProcAddr gdpa =
    (PFN_vkGetDeviceProcAddr)gipa(instance, "vkGetDeviceProcAddr");
  if (!enum_dev || !get_caps || !get_formats || !get_modes || !get_queues ||
      !get_present || !create_device || !gdpa) {
    puts("Missing WSI/device discovery entrypoint");
    goto done;
  }

  r = enum_dev(gpu, NULL, &n, NULL);
  if (r != VK_SUCCESS || !n) { printf("Device extension count failed: %d\n", r); goto done; }
  dev_ext = calloc(n, sizeof(*dev_ext));
  if (!dev_ext) goto done;
  r = enum_dev(gpu, NULL, &n, dev_ext);
  if (r != VK_SUCCESS || !has_ext(dev_ext, n, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
    puts("VK_KHR_swapchain missing"); goto done;
  }

  r = get_caps(gpu, surface, &(VkSurfaceCapabilitiesKHR){0});
  VkSurfaceCapabilitiesKHR caps = {0};
  r = get_caps(gpu, surface, &caps);
  printf("Surface capabilities: %d extent=%ux%u min=%ux%u max=%ux%u usage=0x%x\n",
         r, caps.currentExtent.width, caps.currentExtent.height,
         caps.minImageExtent.width, caps.minImageExtent.height,
         caps.maxImageExtent.width, caps.maxImageExtent.height,
         caps.supportedUsageFlags);
  if (r != VK_SUCCESS || !(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
    goto done;

  r = get_formats(gpu, surface, &format_count, NULL);
  if (r != VK_SUCCESS || !format_count) { printf("Surface formats count failed: %d\n", r); goto done; }
  formats = calloc(format_count, sizeof(*formats));
  if (!formats) goto done;
  r = get_formats(gpu, surface, &format_count, formats);
  if (r != VK_SUCCESS || !format_count) goto done;

  r = get_modes(gpu, surface, &mode_count, NULL);
  if (r != VK_SUCCESS || !mode_count) { printf("Present mode count failed: %d\n", r); goto done; }
  modes = calloc(mode_count, sizeof(*modes));
  if (!modes) goto done;
  r = get_modes(gpu, surface, &mode_count, modes);
  if (r != VK_SUCCESS) goto done;
  int fifo = 0;
  for (uint32_t i = 0; i < mode_count; ++i)
    if (modes[i] == VK_PRESENT_MODE_FIFO_KHR) fifo = 1;
  if (!fifo) { puts("FIFO present mode unavailable"); goto done; }

  VkExtent2D extent = caps.currentExtent;
  if (extent.width == UINT32_MAX) {
    extent.width = 640; extent.height = 480;
    if (extent.width < caps.minImageExtent.width) extent.width = caps.minImageExtent.width;
    if (extent.width > caps.maxImageExtent.width) extent.width = caps.maxImageExtent.width;
    if (extent.height < caps.minImageExtent.height) extent.height = caps.minImageExtent.height;
    if (extent.height > caps.maxImageExtent.height) extent.height = caps.maxImageExtent.height;
  }
  printf("Chosen swapchain extent: %ux%u\n", extent.width, extent.height);
  if (extent.width != 640 || extent.height != 480) {
    puts("The selected display mode is not 640x480"); goto done;
  }

  uint32_t queue_count = 0;
  get_queues(gpu, &queue_count, NULL);
  VkQueueFamilyProperties *queues = calloc(queue_count ? queue_count : 1, sizeof(*queues));
  if (!queues) goto done;
  get_queues(gpu, &queue_count, queues);
  uint32_t family = UINT32_MAX;
  for (uint32_t i = 0; i < queue_count; ++i) {
    VkBool32 supports = VK_FALSE;
    VkResult sr = get_present(gpu, i, surface, &supports);
    printf("Queue[%u] flags=0x%x present=%d support=%u\n", i, queues[i].queueFlags, sr, supports);
    if (sr == VK_SUCCESS && supports && queues[i].queueCount &&
        (queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) { family = i; break; }
  }
  free(queues);
  if (family == UINT32_MAX) { puts("No graphics queue can present to this display"); goto done; }

  VkSurfaceFormatKHR sf = formats[0];
  if (format_count == 1 && sf.format == VK_FORMAT_UNDEFINED) {
    sf.format = VK_FORMAT_B8G8R8A8_UNORM;
    sf.colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
  }
  VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
  if (!(caps.supportedCompositeAlpha & alpha)) {
    const VkCompositeAlphaFlagBitsKHR alternatives[] = {
      VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
      VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
      VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR
    };
    int found = 0;
    for (unsigned i = 0; i < sizeof(alternatives) / sizeof(alternatives[0]); ++i)
      if (caps.supportedCompositeAlpha & alternatives[i]) { alpha = alternatives[i]; found = 1; break; }
    if (!found) { puts("No supported composite alpha mode"); goto done; }
  }

  float priority = 1.0f;
  VkDeviceQueueCreateInfo qci = {
    .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
    .queueFamilyIndex = family, .queueCount = 1, .pQueuePriorities = &priority
  };
  const char *extensions[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
  VkDeviceCreateInfo dci = {
    .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
    .queueCreateInfoCount = 1, .pQueueCreateInfos = &qci,
    .enabledExtensionCount = 1, .ppEnabledExtensionNames = extensions
  };
  r = create_device(gpu, &dci, NULL, &device);
  printf("vkCreateDevice: %d\n", r);
  if (r != VK_SUCCESS) goto done;

  PFN_vkDestroyDevice destroy_device = NULL;
  PFN_vkGetDeviceQueue get_queue = NULL;
  PFN_vkCreateSwapchainKHR create_swapchain = NULL;
  PFN_vkGetSwapchainImagesKHR get_images = NULL;
  PFN_vkDestroySwapchainKHR destroy_swapchain = NULL;
  PFN_vkCreateCommandPool create_pool = NULL;
  PFN_vkDestroyCommandPool destroy_pool = NULL;
  PFN_vkAllocateCommandBuffers alloc_cmd = NULL;
  PFN_vkBeginCommandBuffer begin_cmd = NULL;
  PFN_vkEndCommandBuffer end_cmd = NULL;
  PFN_vkCmdPipelineBarrier barrier = NULL;
  PFN_vkCmdClearColorImage clear_image = NULL;
  PFN_vkCreateSemaphore create_semaphore = NULL;
  PFN_vkDestroySemaphore destroy_semaphore = NULL;
  PFN_vkAcquireNextImageKHR acquire = NULL;
  PFN_vkQueueSubmit submit = NULL;
  PFN_vkQueuePresentKHR present = NULL;
  PFN_vkQueueWaitIdle wait_idle = NULL;
  GET_D(destroy_device, "vkDestroyDevice");
  GET_D(get_queue, "vkGetDeviceQueue");
  GET_D(create_swapchain, "vkCreateSwapchainKHR");
  GET_D(get_images, "vkGetSwapchainImagesKHR");
  GET_D(destroy_swapchain, "vkDestroySwapchainKHR");
  GET_D(create_pool, "vkCreateCommandPool");
  GET_D(destroy_pool, "vkDestroyCommandPool");
  GET_D(alloc_cmd, "vkAllocateCommandBuffers");
  GET_D(begin_cmd, "vkBeginCommandBuffer");
  GET_D(end_cmd, "vkEndCommandBuffer");
  GET_D(barrier, "vkCmdPipelineBarrier");
  GET_D(clear_image, "vkCmdClearColorImage");
  GET_D(create_semaphore, "vkCreateSemaphore");
  GET_D(destroy_semaphore, "vkDestroySemaphore");
  GET_D(acquire, "vkAcquireNextImageKHR");
  GET_D(submit, "vkQueueSubmit");
  GET_D(present, "vkQueuePresentKHR");
  GET_D(wait_idle, "vkQueueWaitIdle");

  VkQueue queue = VK_NULL_HANDLE;
  get_queue(device, family, 0, &queue);
  if (!queue) { puts("vkGetDeviceQueue returned NULL"); goto done; }

  uint32_t image_min = caps.minImageCount + 1;
  if (caps.maxImageCount && image_min > caps.maxImageCount) image_min = caps.maxImageCount;
  VkSwapchainCreateInfoKHR sci = {
    .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
    .surface = surface, .minImageCount = image_min,
    .imageFormat = sf.format, .imageColorSpace = sf.colorSpace,
    .imageExtent = extent, .imageArrayLayers = 1,
    .imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT,
    .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
    .preTransform = caps.currentTransform, .compositeAlpha = alpha,
    .presentMode = VK_PRESENT_MODE_FIFO_KHR, .clipped = VK_TRUE
  };
  r = create_swapchain(device, &sci, NULL, &swapchain);
  printf("vkCreateSwapchainKHR: %d\n", r);
  if (r != VK_SUCCESS) goto done;

  r = get_images(device, swapchain, &image_count, NULL);
  if (r != VK_SUCCESS || !image_count) { printf("vkGetSwapchainImages count: %d\n", r); goto done; }
  images = calloc(image_count, sizeof(*images));
  if (!images) goto done;
  r = get_images(device, swapchain, &image_count, images);
  if (r != VK_SUCCESS) goto done;

  VkCommandPoolCreateInfo pci = {
    .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
    .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
    .queueFamilyIndex = family
  };
  r = create_pool(device, &pci, NULL, &pool);
  printf("vkCreateCommandPool: %d\n", r);
  if (r != VK_SUCCESS) goto done;
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkCommandBufferAllocateInfo cai = {
    .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
    .commandPool = pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1
  };
  r = alloc_cmd(device, &cai, &cmd);
  if (r != VK_SUCCESS) { printf("vkAllocateCommandBuffers: %d\n", r); goto done; }

  VkSemaphoreCreateInfo sem_info = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
  r = create_semaphore(device, &sem_info, NULL, &acquired);
  if (r != VK_SUCCESS) { printf("create acquire semaphore: %d\n", r); goto done; }
  r = create_semaphore(device, &sem_info, NULL, &rendered);
  if (r != VK_SUCCESS) { printf("create render semaphore: %d\n", r); goto done; }

  uint32_t image_index = 0;
  r = acquire(device, swapchain, 5000000000ull, acquired, VK_NULL_HANDLE, &image_index);
  printf("vkAcquireNextImageKHR: %d image=%u\n", r, image_index);
  if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) goto done;

  VkCommandBufferBeginInfo begin_info = {
    .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
    .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT
  };
  r = begin_cmd(cmd, &begin_info);
  if (r != VK_SUCCESS) { printf("vkBeginCommandBuffer: %d\n", r); goto done; }
  VkImageSubresourceRange range = {
    .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .baseMipLevel = 0, .levelCount = 1,
    .baseArrayLayer = 0, .layerCount = 1
  };
  VkImageMemoryBarrier to_transfer = {
    .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
    .srcAccessMask = 0, .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
    .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
    .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
    .image = images[image_index], .subresourceRange = range
  };
  barrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
          0, 0, NULL, 0, NULL, 1, &to_transfer);
  VkClearColorValue color = { .float32 = {0.025f, 0.045f, 0.12f, 1.0f} };
  clear_image(cmd, images[image_index], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1, &range);
  VkImageMemoryBarrier to_present = {
    .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
    .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = 0,
    .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, .newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
    .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
    .image = images[image_index], .subresourceRange = range
  };
  barrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
          0, 0, NULL, 0, NULL, 1, &to_present);
  r = end_cmd(cmd);
  if (r != VK_SUCCESS) { printf("vkEndCommandBuffer: %d\n", r); goto done; }

  VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
  VkSubmitInfo si = {
    .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
    .waitSemaphoreCount = 1, .pWaitSemaphores = &acquired, .pWaitDstStageMask = &wait_stage,
    .commandBufferCount = 1, .pCommandBuffers = &cmd,
    .signalSemaphoreCount = 1, .pSignalSemaphores = &rendered
  };
  r = submit(queue, 1, &si, VK_NULL_HANDLE);
  printf("vkQueueSubmit: %d\n", r);
  if (r != VK_SUCCESS) goto done;
  VkPresentInfoKHR pi = {
    .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
    .waitSemaphoreCount = 1, .pWaitSemaphores = &rendered,
    .swapchainCount = 1, .pSwapchains = &swapchain, .pImageIndices = &image_index
  };
  r = present(queue, &pi);
  printf("vkQueuePresentKHR: %d\n", r);
  VkResult idle = wait_idle(queue);
  printf("vkQueueWaitIdle: %d\n", idle);
  passed = ((r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) && idle == VK_SUCCESS);

done:
  if (device) {
    if (acquired && destroy_semaphore) destroy_semaphore(device, acquired, NULL);
    if (rendered && destroy_semaphore) destroy_semaphore(device, rendered, NULL);
    if (pool && destroy_pool) destroy_pool(device, pool, NULL);
    if (swapchain && destroy_swapchain) destroy_swapchain(device, swapchain, NULL);
    if (destroy_device) destroy_device(device, NULL);
  }
  free(images); free(formats); free(modes); free(dev_ext);
  report("DISPLAY_FRAME_640x480", passed);
  return passed;
}

int main(void) {
  setvbuf(stdout, NULL, _IONBF, 0);
  puts("DARKZzz Vulkan KHR_display one-frame probe");
  puts("Target: 640x480 on the R36S panel; no SDL window or system driver install");
  void *lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
  if (!lib) { fprintf(stderr, "FAIL dlopen libvulkan.so.1: %s\n", dlerror()); return 1; }
  PFN_GIPA gipa = (PFN_GIPA)dlsym(lib, "vkGetInstanceProcAddr");
  if (!gipa) { fprintf(stderr, "FAIL vkGetInstanceProcAddr\n"); dlclose(lib); return 2; }

  PFN_vkEnumerateInstanceExtensionProperties enum_ie =
    (PFN_vkEnumerateInstanceExtensionProperties)gipa(VK_NULL_HANDLE, "vkEnumerateInstanceExtensionProperties");
  PFN_vkEnumerateInstanceVersion enum_version =
    (PFN_vkEnumerateInstanceVersion)gipa(VK_NULL_HANDLE, "vkEnumerateInstanceVersion");
  PFN_vkCreateInstance create_instance =
    (PFN_vkCreateInstance)gipa(VK_NULL_HANDLE, "vkCreateInstance");
  if (!enum_ie || !create_instance) { puts("Missing instance entrypoints"); dlclose(lib); return 3; }

  uint32_t loader_version = VK_API_VERSION_1_0;
  if (enum_version) enum_version(&loader_version);
  printf("Loader API: %u.%u.%u\n", VK_VERSION_MAJOR(loader_version),
         VK_VERSION_MINOR(loader_version), VK_VERSION_PATCH(loader_version));
  uint32_t ec = 0;
  VkResult r = enum_ie(NULL, &ec, NULL);
  if (r != VK_SUCCESS || !ec) { printf("Instance extension query: %d\n", r); dlclose(lib); return 4; }
  VkExtensionProperties *ie = calloc(ec, sizeof(*ie));
  if (!ie) { dlclose(lib); return 5; }
  r = enum_ie(NULL, &ec, ie);
  if (r != VK_SUCCESS) { free(ie); dlclose(lib); return 6; }
  int has_surface = has_ext(ie, ec, VK_KHR_SURFACE_EXTENSION_NAME);
  int has_display = has_ext(ie, ec, VK_KHR_DISPLAY_EXTENSION_NAME);
  printf("VK_KHR_surface: %s\n", has_surface ? "YES" : "NO");
  printf("VK_KHR_display: %s\n", has_display ? "YES" : "NO");
  if (!has_surface || !has_display) {
    puts("No KHR_display WSI from loader/ICD; cannot present without another WSI path");
    free(ie); dlclose(lib); return 7;
  }

  const char *enabled[] = { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_DISPLAY_EXTENSION_NAME };
  VkApplicationInfo ai = {
    .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
    .pApplicationName = "DARKZzz KHR_display Probe", .applicationVersion = 1,
    .pEngineName = "standalone-display-probe", .engineVersion = 1,
    .apiVersion = VK_API_VERSION_1_0
  };
  VkInstanceCreateInfo ici = {
    .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
    .pApplicationInfo = &ai,
    .enabledExtensionCount = 2, .ppEnabledExtensionNames = enabled
  };
  VkInstance instance = VK_NULL_HANDLE;
  r = create_instance(&ici, NULL, &instance);
  printf("vkCreateInstance: %d\n", r);
  if (r != VK_SUCCESS) { free(ie); dlclose(lib); return 8; }

  PFN_vkDestroyInstance destroy_instance = NULL;
  PFN_vkEnumeratePhysicalDevices enum_physical = NULL;
  PFN_vkGetPhysicalDeviceProperties get_props = NULL;
  PFN_vkGetPhysicalDeviceDisplayPropertiesKHR get_displays = NULL;
  PFN_vkGetDisplayModePropertiesKHR get_modes = NULL;
  PFN_vkGetPhysicalDeviceDisplayPlanePropertiesKHR get_planes = NULL;
  PFN_vkGetDisplayPlaneSupportedDisplaysKHR get_supported_displays = NULL;
  PFN_vkGetDisplayPlaneCapabilitiesKHR get_plane_caps = NULL;
  PFN_vkCreateDisplayPlaneSurfaceKHR create_display_surface = NULL;
  PFN_vkDestroySurfaceKHR destroy_surface = NULL;

  GET_I(destroy_instance, "vkDestroyInstance");
  GET_I(enum_physical, "vkEnumeratePhysicalDevices");
  GET_I(get_props, "vkGetPhysicalDeviceProperties");
  GET_I(get_displays, "vkGetPhysicalDeviceDisplayPropertiesKHR");
  GET_I(get_modes, "vkGetDisplayModePropertiesKHR");
  GET_I(get_planes, "vkGetPhysicalDeviceDisplayPlanePropertiesKHR");
  GET_I(get_supported_displays, "vkGetDisplayPlaneSupportedDisplaysKHR");
  GET_I(get_plane_caps, "vkGetDisplayPlaneCapabilitiesKHR");
  GET_I(create_display_surface, "vkCreateDisplayPlaneSurfaceKHR");
  GET_I(destroy_surface, "vkDestroySurfaceKHR");

  uint32_t gpu_count = 0;
  r = enum_physical(instance, &gpu_count, NULL);
  printf("Physical devices: %d count=%u\n", r, gpu_count);
  if (r != VK_SUCCESS || !gpu_count) goto done;
  VkPhysicalDevice *gpus = calloc(gpu_count, sizeof(*gpus));
  if (!gpus) goto done;
  enum_physical(instance, &gpu_count, gpus);

  int final_pass = 0;
  for (uint32_t g = 0; g < gpu_count && !final_pass; ++g) {
    VkPhysicalDeviceProperties props = {0};
    get_props(gpus[g], &props);
    printf("\nGPU[%u]: %s API %u.%u.%u\n", g, props.deviceName,
           VK_VERSION_MAJOR(props.apiVersion), VK_VERSION_MINOR(props.apiVersion),
           VK_VERSION_PATCH(props.apiVersion));

    uint32_t display_count = 0;
    r = get_displays(gpus[g], &display_count, NULL);
    printf("Displays query: %d count=%u\n", r, display_count);
    if (r != VK_SUCCESS || !display_count) continue;
    VkDisplayPropertiesKHR *displays = calloc(display_count, sizeof(*displays));
    if (!displays) continue;
    r = get_displays(gpus[g], &display_count, displays);
    if (r != VK_SUCCESS) { free(displays); continue; }

    uint32_t plane_count = 0;
    r = get_planes(gpus[g], &plane_count, NULL);
    printf("Display planes query: %d count=%u\n", r, plane_count);
    if (r != VK_SUCCESS || !plane_count) { free(displays); continue; }
    VkDisplayPlanePropertiesKHR *planes = calloc(plane_count, sizeof(*planes));
    if (!planes) { free(displays); continue; }
    r = get_planes(gpus[g], &plane_count, planes);
    if (r != VK_SUCCESS) { free(planes); free(displays); continue; }

    for (uint32_t d = 0; d < display_count && !final_pass; ++d) {
      printf("Display[%u]: %s resolution=%ux%u\n", d,
             displays[d].displayName ? displays[d].displayName : "(unnamed)",
             displays[d].physicalResolution.width, displays[d].physicalResolution.height);
      uint32_t mode_count = 0;
      r = get_modes(gpus[g], displays[d].display, &mode_count, NULL);
      if (r != VK_SUCCESS || !mode_count) continue;
      VkDisplayModePropertiesKHR *modes = calloc(mode_count, sizeof(*modes));
      if (!modes) continue;
      r = get_modes(gpus[g], displays[d].display, &mode_count, modes);
      if (r != VK_SUCCESS) { free(modes); continue; }

      for (uint32_t m = 0; m < mode_count && !final_pass; ++m) {
        VkExtent2D e = modes[m].parameters.visibleRegion;
        printf("  mode[%u]: %ux%u @%u mHz\n", m, e.width, e.height,
               modes[m].parameters.refreshRate);
        if (e.width != 640 || e.height != 480) continue;

        for (uint32_t p = 0; p < plane_count && !final_pass; ++p) {
          uint32_t supported_count = 0;
          r = get_supported_displays(gpus[g], p, &supported_count, NULL);
          if (r != VK_SUCCESS || !supported_count) continue;
          VkDisplayKHR *supported = calloc(supported_count, sizeof(*supported));
          if (!supported) continue;
          r = get_supported_displays(gpus[g], p, &supported_count, supported);
          int matches = 0;
          if (r == VK_SUCCESS)
            for (uint32_t s = 0; s < supported_count; ++s)
              if (supported[s] == displays[d].display) matches = 1;
          free(supported);
          if (!matches) continue;

          VkDisplayPlaneCapabilitiesKHR caps = {0};
          r = get_plane_caps(gpus[g], modes[m].displayMode, p, &caps);
          printf("    plane[%u] currentDisplay=%s stack=%u caps=%d alpha=0x%x\n",
                 p, planes[p].currentDisplay == displays[d].display ? "selected" : "other",
                 planes[p].currentStackIndex, r, caps.supportedAlpha);
          if (r != VK_SUCCESS) continue;

          VkDisplayPlaneAlphaFlagBitsKHR alpha = VK_DISPLAY_PLANE_ALPHA_OPAQUE_BIT_KHR;
          if (!(caps.supportedAlpha & alpha)) {
            const VkDisplayPlaneAlphaFlagBitsKHR alternatives[] = {
              VK_DISPLAY_PLANE_ALPHA_GLOBAL_BIT_KHR,
              VK_DISPLAY_PLANE_ALPHA_PER_PIXEL_BIT_KHR,
              VK_DISPLAY_PLANE_ALPHA_PER_PIXEL_PREMULTIPLIED_BIT_KHR
            };
            int chosen = 0;
            for (unsigned a = 0; a < sizeof(alternatives)/sizeof(alternatives[0]); ++a)
              if (caps.supportedAlpha & alternatives[a]) { alpha = alternatives[a]; chosen = 1; break; }
            if (!chosen) continue;
          }
          VkDisplayPlaneSurfaceCreateInfoKHR sci = {
            .sType = VK_STRUCTURE_TYPE_DISPLAY_PLANE_SURFACE_CREATE_INFO_KHR,
            .displayMode = modes[m].displayMode,
            .planeIndex = p,
            .planeStackIndex = planes[p].currentStackIndex,
            .transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR,
            .globalAlpha = 1.0f,
            .alphaMode = alpha,
            .imageExtent = e
          };
          VkSurfaceKHR surface = VK_NULL_HANDLE;
          r = create_display_surface(instance, &sci, NULL, &surface);
          printf("    vkCreateDisplayPlaneSurfaceKHR: %d\n", r);
          if (r != VK_SUCCESS) continue;
          printf("    Attempting one real Vulkan present at %ux%u\n", e.width, e.height);
          final_pass = present_surface(gipa, instance, gpus[g], surface);
          destroy_surface(instance, surface, NULL);
          if (final_pass) break;
        }
      }
      free(modes);
    }
    free(planes);
    free(displays);
  }
  free(gpus);
  printf("\nDISPLAY_PRESENT_640x480=%s\n", final_pass ? "PASS" : "FAIL");
  destroy_instance(instance, NULL);
  free(ie);
  dlclose(lib);
  return final_pass ? 0 : 30;

done:
  if (instance && destroy_instance) destroy_instance(instance, NULL);
  free(ie);
  dlclose(lib);
  return 31;
}
