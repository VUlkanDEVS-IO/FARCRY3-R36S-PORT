#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define LOAD(name) do { *(void **)(&name) = dlsym(lib, #name); if (!(name)) { fprintf(stderr, "MISSING_SYMBOL %s\n", #name); return 20; } } while (0)
#define HAS_EXT(n) has_ext(exts, ec, (n))
static int has_ext(VkExtensionProperties *p, uint32_t n, const char *name) {
  for (uint32_t i=0;i<n;i++) if (!strcmp(p[i].extensionName,name)) return 1;
  return 0;
}
static void result(const char *k, int v) { printf("%-38s %s\n", k, v ? "YES" : "NO"); }
int main(void) {
  setvbuf(stdout, NULL, _IONBF, 0);
  printf("DARKZzz Vulkan Probe / R36S ARM64\n");
  printf("Build ABI: glibc-compatible ARM64; runtime kernel/GPU detected separately\n");
  void *lib = dlopen("libvulkan.so.1", RTLD_NOW|RTLD_LOCAL);
  if (!lib) { fprintf(stderr,"FAIL dlopen libvulkan.so.1: %s\n",dlerror()); return 10; }
  PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)dlsym(lib,"vkGetInstanceProcAddr");
  if (!vkGetInstanceProcAddr) { fprintf(stderr,"FAIL vkGetInstanceProcAddr\n"); return 11; }
  PFN_vkEnumerateInstanceVersion enumVersion = (PFN_vkEnumerateInstanceVersion)vkGetInstanceProcAddr(VK_NULL_HANDLE,"vkEnumerateInstanceVersion");
  uint32_t loaderVersion = VK_API_VERSION_1_0;
  if (enumVersion && enumVersion(&loaderVersion)!=VK_SUCCESS) loaderVersion=VK_API_VERSION_1_0;
  printf("Loader API: %u.%u.%u\n",VK_VERSION_MAJOR(loaderVersion),VK_VERSION_MINOR(loaderVersion),VK_VERSION_PATCH(loaderVersion));
  uint32_t appApi=loaderVersion<VK_API_VERSION_1_3?loaderVersion:VK_API_VERSION_1_3;
  if(appApi<VK_API_VERSION_1_0) appApi=VK_API_VERSION_1_0;
  printf("Requested instance API: %u.%u.%u\n",VK_VERSION_MAJOR(appApi),VK_VERSION_MINOR(appApi),VK_VERSION_PATCH(appApi));
  PFN_vkCreateInstance vkCreateInstance=(PFN_vkCreateInstance)vkGetInstanceProcAddr(VK_NULL_HANDLE,"vkCreateInstance");
  if (!vkCreateInstance) return 12;
  PFN_vkEnumerateInstanceExtensionProperties EnumInstanceExt=(PFN_vkEnumerateInstanceExtensionProperties)vkGetInstanceProcAddr(VK_NULL_HANDLE,"vkEnumerateInstanceExtensionProperties");
  uint32_t iec=0; VkExtensionProperties *ie=NULL;
  if(EnumInstanceExt && EnumInstanceExt(NULL,&iec,NULL)==VK_SUCCESS){
    ie=calloc(iec?iec:1,sizeof(*ie)); if(ie) EnumInstanceExt(NULL,&iec,ie);
  }
  printf("Instance extensions: %u\n",iec);
  const char *wsi[]={"VK_KHR_surface","VK_KHR_display","VK_KHR_xcb_surface","VK_KHR_wayland_surface","VK_KHR_get_physical_device_properties2"};
  const char *enabled[3]; uint32_t enabledCount=0;
  for(unsigned i=0;i<5;i++) result(wsi[i],ie&&has_ext(ie,iec,wsi[i]));
  if(ie&&has_ext(ie,iec,VK_KHR_SURFACE_EXTENSION_NAME)) enabled[enabledCount++]=VK_KHR_SURFACE_EXTENSION_NAME;
  int hasDisplay=ie&&has_ext(ie,iec,VK_KHR_DISPLAY_EXTENSION_NAME);
  if(hasDisplay) enabled[enabledCount++]=VK_KHR_DISPLAY_EXTENSION_NAME;
  if(ie&&has_ext(ie,iec,VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME)) enabled[enabledCount++]=VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME;
  VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.pApplicationName="DARKZzz Vulkan Probe",.applicationVersion=1,.pEngineName="standalone-probe",.engineVersion=1,.apiVersion=appApi};
  VkInstanceCreateInfo ci={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app,.enabledExtensionCount=enabledCount,.ppEnabledExtensionNames=enabled};
  VkInstance instance=VK_NULL_HANDLE;
  VkResult vr=vkCreateInstance(&ci,NULL,&instance);
  printf("vkCreateInstance: %d\n",vr);
  if (vr!=VK_SUCCESS) return 13;
  PFN_vkDestroyInstance DestroyInstance=(PFN_vkDestroyInstance)vkGetInstanceProcAddr(instance,"vkDestroyInstance");
  PFN_vkEnumeratePhysicalDevices EnumPhysical=(PFN_vkEnumeratePhysicalDevices)vkGetInstanceProcAddr(instance,"vkEnumeratePhysicalDevices");
  PFN_vkGetPhysicalDeviceProperties GetProps=(PFN_vkGetPhysicalDeviceProperties)vkGetInstanceProcAddr(instance,"vkGetPhysicalDeviceProperties");
  PFN_vkGetPhysicalDeviceFeatures GetFeatures=(PFN_vkGetPhysicalDeviceFeatures)vkGetInstanceProcAddr(instance,"vkGetPhysicalDeviceFeatures");
  PFN_vkGetPhysicalDeviceQueueFamilyProperties GetQueues=(PFN_vkGetPhysicalDeviceQueueFamilyProperties)vkGetInstanceProcAddr(instance,"vkGetPhysicalDeviceQueueFamilyProperties");
  PFN_vkEnumerateDeviceExtensionProperties EnumExt=(PFN_vkEnumerateDeviceExtensionProperties)vkGetInstanceProcAddr(instance,"vkEnumerateDeviceExtensionProperties");
  PFN_vkCreateDevice CreateDevice=(PFN_vkCreateDevice)vkGetInstanceProcAddr(instance,"vkCreateDevice");
  if (!DestroyInstance||!EnumPhysical||!GetProps||!GetFeatures||!GetQueues||!EnumExt||!CreateDevice) return 14;
  uint32_t count=0; vr=EnumPhysical(instance,&count,NULL);
  printf("vkEnumeratePhysicalDevices: %d, count=%u\n",vr,count);
  if (vr!=VK_SUCCESS||!count) { DestroyInstance(instance,NULL); return 15; }
  VkPhysicalDevice *gpus=calloc(count,sizeof(*gpus)); if(!gpus)return 16;
  vr=EnumPhysical(instance,&count,gpus); if(vr!=VK_SUCCESS)return 17;
  int overall=0; int xenosCoreCompatible=0;
  for(uint32_t d=0;d<count;d++){
    VkPhysicalDeviceProperties p={0}; GetProps(gpus[d],&p);
    VkPhysicalDeviceFeatures f={0}; GetFeatures(gpus[d],&f);
    printf("\nGPU[%u]: %s\n",d,p.deviceName);
    printf("Vendor/device: %04x:%04x  type=%u\n",p.vendorID,p.deviceID,p.deviceType);
    printf("Device API: %u.%u.%u  driver=%u\n",VK_VERSION_MAJOR(p.apiVersion),VK_VERSION_MINOR(p.apiVersion),VK_VERSION_PATCH(p.apiVersion),p.driverVersion);
    printf("Limits: maxImage2D=%u maxColorAttachments=%u\n",p.limits.maxImageDimension2D,p.limits.maxColorAttachments);
    if(hasDisplay){
      PFN_vkGetPhysicalDeviceDisplayPropertiesKHR GetDisplays=(PFN_vkGetPhysicalDeviceDisplayPropertiesKHR)vkGetInstanceProcAddr(instance,"vkGetPhysicalDeviceDisplayPropertiesKHR");
      PFN_vkGetDisplayModePropertiesKHR GetDisplayModes=(PFN_vkGetDisplayModePropertiesKHR)vkGetInstanceProcAddr(instance,"vkGetDisplayModePropertiesKHR");
      PFN_vkGetPhysicalDeviceDisplayPlanePropertiesKHR GetPlanes=(PFN_vkGetPhysicalDeviceDisplayPlanePropertiesKHR)vkGetInstanceProcAddr(instance,"vkGetPhysicalDeviceDisplayPlanePropertiesKHR");
      if(GetDisplays){
        uint32_t dc=0; VkResult dvr=GetDisplays(gpus[d],&dc,NULL);
        printf("VK_KHR_display query: %d, displays=%u\n",dvr,dc);
        if(dvr==VK_SUCCESS&&dc){
          VkDisplayPropertiesKHR *dp=calloc(dc,sizeof(*dp));
          if(dp&&GetDisplays(gpus[d],&dc,dp)==VK_SUCCESS) for(uint32_t k=0;k<dc;k++){
            printf("Display[%u]: %s current=%ux%u\n",k,dp[k].displayName?dp[k].displayName:"(unnamed)",dp[k].physicalResolution.width,dp[k].physicalResolution.height);
            if(GetDisplayModes){
              uint32_t mc=0; VkResult mvr=GetDisplayModes(gpus[d],dp[k].display,&mc,NULL);
              printf("  display modes query=%d count=%u\n",mvr,mc);
              if(mvr==VK_SUCCESS&&mc){
                VkDisplayModePropertiesKHR *mp=calloc(mc,sizeof(*mp));
                if(mp&&GetDisplayModes(gpus[d],dp[k].display,&mc,mp)==VK_SUCCESS)
                  for(uint32_t z=0;z<mc;z++) printf("  mode[%u]=%ux%u @%u mHz\n",z,mp[z].parameters.visibleRegion.width,mp[z].parameters.visibleRegion.height,mp[z].parameters.refreshRate);
                free(mp);
              }
            }
          }
          free(dp);
        }
      } else printf("VK_KHR_display entrypoint: unavailable\n");
      if(GetPlanes){
        uint32_t pc=0; VkResult pvr=GetPlanes(gpus[d],&pc,NULL);
        printf("Display planes query=%d count=%u\n",pvr,pc);
      }
    } else printf("VK_KHR_display not enabled; DRM/KMS WSI not available through this ICD\n");
    printf("Core feature flags (Xenos-relevant):\n");
    result("geometryShader",f.geometryShader);
    result("tessellationShader",f.tessellationShader);
    result("fillModeNonSolid",f.fillModeNonSolid);
    result("sampleRateShading",f.sampleRateShading);
    result("vertexPipelineStoresAndAtomics",f.vertexPipelineStoresAndAtomics);
    result("fragmentStoresAndAtomics",f.fragmentStoresAndAtomics);
    result("shaderInt64",f.shaderInt64);
    result("shaderStorageImageExtendedFormats",f.shaderStorageImageExtendedFormats);
    uint32_t ec=0; EnumExt(gpus[d],NULL,&ec,NULL);
    VkExtensionProperties *exts=calloc(ec?ec:1,sizeof(*exts));
    if(exts) EnumExt(gpus[d],NULL,&ec,exts);
    printf("Device extensions: %u\n",ec);
    const char *want[]={"VK_KHR_dynamic_rendering","VK_KHR_synchronization2","VK_KHR_maintenance4","VK_KHR_timeline_semaphore","VK_EXT_fragment_shader_interlock","VK_EXT_sample_locations","VK_KHR_shader_float16_int8","VK_EXT_shader_atomic_float","VK_EXT_robustness2","VK_KHR_swapchain","VK_KHR_display","VK_KHR_get_physical_device_properties2"};
    for(unsigned i=0;i<sizeof(want)/sizeof(want[0]);i++) result(want[i],exts&&HAS_EXT(want[i]));
    const char *optionalExts[]={"VK_EXT_fragment_shader_interlock","VK_EXT_custom_border_color","VK_EXT_robustness2","VK_EXT_extended_dynamic_state3","VK_EXT_shader_stencil_export","VK_EXT_memory_budget","VK_KHR_dedicated_allocation","VK_KHR_get_memory_requirements2","VK_KHR_bind_memory2","VK_KHR_image_format_list","VK_KHR_spirv_1_4"};
    for(unsigned i=0;i<sizeof(optionalExts)/sizeof(optionalExts[0]);i++) result(optionalExts[i],exts&&HAS_EXT(optionalExts[i]));
    PFN_vkGetPhysicalDeviceFeatures2 GetFeatures2=(PFN_vkGetPhysicalDeviceFeatures2)vkGetInstanceProcAddr(instance,"vkGetPhysicalDeviceFeatures2");
    if(!GetFeatures2) GetFeatures2=(PFN_vkGetPhysicalDeviceFeatures2)vkGetInstanceProcAddr(instance,"vkGetPhysicalDeviceFeatures2KHR");
    if(GetFeatures2 && p.apiVersion>=VK_API_VERSION_1_1){
      VkPhysicalDeviceVulkan13Features f13={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
      VkPhysicalDeviceVulkan12Features f12={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
      VkPhysicalDeviceDynamicRenderingFeatures dynamicRendering={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES};
      VkPhysicalDeviceSynchronization2Features synchronization2={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES};
      VkPhysicalDeviceMaintenance4Features maintenance4={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_4_FEATURES};
      VkPhysicalDeviceFragmentShaderInterlockFeaturesEXT interlock={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADER_INTERLOCK_FEATURES_EXT};
      VkPhysicalDeviceCustomBorderColorFeaturesEXT border={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CUSTOM_BORDER_COLOR_FEATURES_EXT};
      VkPhysicalDeviceRobustness2FeaturesEXT robust2={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT};
      VkPhysicalDeviceExtendedDynamicState3FeaturesEXT dyn3={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_3_FEATURES_EXT};
      void *chain=NULL;
      if(p.apiVersion<VK_API_VERSION_1_3 || appApi<VK_API_VERSION_1_3){
        if(exts&&HAS_EXT("VK_KHR_dynamic_rendering")){dynamicRendering.pNext=chain;chain=&dynamicRendering;}
        if(exts&&HAS_EXT("VK_KHR_synchronization2")){synchronization2.pNext=chain;chain=&synchronization2;}
        if(exts&&HAS_EXT("VK_KHR_maintenance4")){maintenance4.pNext=chain;chain=&maintenance4;}
      }
      if(p.apiVersion>=VK_API_VERSION_1_3 && appApi>=VK_API_VERSION_1_3){f13.pNext=chain;chain=&f13;}
      if(p.apiVersion>=VK_API_VERSION_1_2 && appApi>=VK_API_VERSION_1_2){f12.pNext=chain;chain=&f12;}
      if(exts&&HAS_EXT("VK_EXT_fragment_shader_interlock")){interlock.pNext=chain;chain=&interlock;}
      if(exts&&HAS_EXT("VK_EXT_custom_border_color")){border.pNext=chain;chain=&border;}
      if(exts&&HAS_EXT("VK_EXT_robustness2")){robust2.pNext=chain;chain=&robust2;}
      if(exts&&HAS_EXT("VK_EXT_extended_dynamic_state3")){dyn3.pNext=chain;chain=&dyn3;}
      VkPhysicalDeviceFeatures2 f2={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,.pNext=chain};
      GetFeatures2(gpus[d],&f2);
      if(p.apiVersion>=VK_API_VERSION_1_2 && appApi>=VK_API_VERSION_1_2){
        printf("Vulkan 1.2 feature flags:\n");
        result("bufferDeviceAddress",f12.bufferDeviceAddress);
        result("runtimeDescriptorArray",f12.runtimeDescriptorArray);
        result("descriptorBindingPartiallyBound",f12.descriptorBindingPartiallyBound);
        result("descriptorBindingSampledImageUpdateAfterBind",f12.descriptorBindingSampledImageUpdateAfterBind);
        result("descriptorBindingUpdateUnusedWhilePending",f12.descriptorBindingUpdateUnusedWhilePending);
        result("scalarBlockLayout",f12.scalarBlockLayout);
        result("uniformBufferStandardLayout",f12.uniformBufferStandardLayout);
      }
      if(p.apiVersion>=VK_API_VERSION_1_3 && appApi>=VK_API_VERSION_1_3){
        printf("Vulkan 1.3 feature flags:\n");
        result("dynamicRendering",f13.dynamicRendering);
        result("synchronization2",f13.synchronization2);
        result("maintenance4",f13.maintenance4);
        result("shaderDemoteToHelperInvocation",f13.shaderDemoteToHelperInvocation);
      } else {
        if(exts&&HAS_EXT("VK_KHR_dynamic_rendering")) result("dynamicRendering (KHR)",dynamicRendering.dynamicRendering);
        if(exts&&HAS_EXT("VK_KHR_synchronization2")) result("synchronization2 (KHR)",synchronization2.synchronization2);
        if(exts&&HAS_EXT("VK_KHR_maintenance4")) result("maintenance4 (KHR)",maintenance4.maintenance4);
      }
      if(exts&&HAS_EXT("VK_EXT_fragment_shader_interlock")){
        result("fragmentShaderSampleInterlock",interlock.fragmentShaderSampleInterlock);
        result("fragmentShaderPixelInterlock",interlock.fragmentShaderPixelInterlock);
      }
      if(exts&&HAS_EXT("VK_EXT_custom_border_color")){
        result("customBorderColors",border.customBorderColors);
        result("customBorderColorWithoutFormat",border.customBorderColorWithoutFormat);
      }
      if(exts&&HAS_EXT("VK_EXT_robustness2")) result("nullDescriptor",robust2.nullDescriptor);
      if(exts&&HAS_EXT("VK_EXT_extended_dynamic_state3")){
        result("extendedDynamicState3ColorBlendEnable",dyn3.extendedDynamicState3ColorBlendEnable);
        result("extendedDynamicState3ColorBlendEquation",dyn3.extendedDynamicState3ColorBlendEquation);
        result("extendedDynamicState3ColorWriteMask",dyn3.extendedDynamicState3ColorWriteMask);
      }
    } else printf("Vulkan features2 query unavailable or API < 1.1\n");
    if(p.apiVersion>=VK_API_VERSION_1_3 && appApi<VK_API_VERSION_1_3)
      puts("WARNING: ICD advertises Vulkan 1.3 but loader cannot request 1.3; private newer loader required for Xenos.");
    uint32_t qc=0; GetQueues(gpus[d],&qc,NULL);
    VkQueueFamilyProperties *q=calloc(qc?qc:1,sizeof(*q)); if(q)GetQueues(gpus[d],&qc,q);
    int graphics=0,compute=0,combined=0; uint32_t family=UINT32_MAX;
    for(uint32_t j=0;j<qc;j++){
      printf("Queue[%u]: flags=0x%x count=%u\n",j,q[j].queueFlags,q[j].queueCount);
      if(q[j].queueCount&&(q[j].queueFlags&VK_QUEUE_GRAPHICS_BIT))graphics=1;
      if(q[j].queueCount&&(q[j].queueFlags&VK_QUEUE_COMPUTE_BIT))compute=1;
      if(q[j].queueCount&&(q[j].queueFlags&VK_QUEUE_GRAPHICS_BIT)&&(q[j].queueFlags&VK_QUEUE_COMPUTE_BIT)){
        combined=1; if(family==UINT32_MAX)family=j;
      }
    }
    result("graphics queue",graphics); result("compute queue",compute); result("combined graphics+compute queue",combined);
    int xenosGpu=(p.apiVersion>=VK_API_VERSION_1_3 && appApi>=VK_API_VERSION_1_3 &&
                  f.vertexPipelineStoresAndAtomics && f.fragmentStoresAndAtomics &&
                  combined);
    if(!graphics || !compute || !combined || !f.vertexPipelineStoresAndAtomics ||
       !f.fragmentStoresAndAtomics) overall=1;
    if(combined){
      float priority=1.0f; VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=family,.queueCount=1,.pQueuePriorities=&priority};
      VkPhysicalDeviceFeatures enabledCore={.vertexPipelineStoresAndAtomics=VK_TRUE,.fragmentStoresAndAtomics=VK_TRUE,.fillModeNonSolid=f.fillModeNonSolid?VK_TRUE:VK_FALSE};
      VkDeviceCreateInfo di={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi,.pEnabledFeatures=&enabledCore};
      VkDevice dev=VK_NULL_HANDLE; VkResult dr=CreateDevice(gpus[d],&di,NULL,&dev);
      printf("vkCreateDevice (Xenos required core features enabled): %d\n",dr);
      if(dr==VK_SUCCESS){
        PFN_vkGetDeviceProcAddr GetDeviceProcAddr=(PFN_vkGetDeviceProcAddr)vkGetInstanceProcAddr(instance,"vkGetDeviceProcAddr");
        PFN_vkDestroyDevice DestroyDevice=GetDeviceProcAddr?(PFN_vkDestroyDevice)GetDeviceProcAddr(dev,"vkDestroyDevice"):NULL;
        PFN_vkGetDeviceQueue GetDeviceQueue=GetDeviceProcAddr?(PFN_vkGetDeviceQueue)GetDeviceProcAddr(dev,"vkGetDeviceQueue"):NULL;
        VkQueue queue=VK_NULL_HANDLE;
        if(GetDeviceQueue)GetDeviceQueue(dev,family,0,&queue);
        result("graphics+compute queue retrieval",queue!=VK_NULL_HANDLE);
        if(xenosGpu && queue!=VK_NULL_HANDLE) xenosCoreCompatible=1;
        if(queue==VK_NULL_HANDLE) overall=1;
        if(DestroyDevice)DestroyDevice(dev,NULL);
        result("device creation with Xenos core features",1);
      } else { result("device creation with Xenos core features",0); overall=1; }
    } else overall=1;
    free(q); free(exts);
  }
  free(gpus); free(ie); DestroyInstance(instance,NULL); dlclose(lib);
  printf("\nXENOS_CORE_COMPATIBLE=%s\n",xenosCoreCompatible?"YES":"NO");
  printf("PROBE_RESULT=%s\n",overall?"PARTIAL_FAIL":"PASS_CORE_VULKAN");
  return overall?30:0;
}
