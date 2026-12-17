#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct SDL_Window SDL_Window;
typedef bool (*PFN_SDL_Init)(uint32_t);
typedef void (*PFN_SDL_Quit)(void);
typedef SDL_Window *(*PFN_SDL_CreateWindow)(const char *, int, int, uint64_t);
typedef void (*PFN_SDL_DestroyWindow)(SDL_Window *);
typedef bool (*PFN_SDL_Vulkan_LoadLibrary)(const char *);
typedef void (*PFN_SDL_Vulkan_UnloadLibrary)(void);
typedef const char * const *(*PFN_SDL_Vulkan_GetInstanceExtensions)(uint32_t *);
typedef bool (*PFN_SDL_Vulkan_CreateSurface)(SDL_Window *, VkInstance, const VkAllocationCallbacks *, VkSurfaceKHR *);
typedef const char *(*PFN_SDL_GetError)(void);
typedef const char *(*PFN_SDL_GetCurrentVideoDriver)(void);

#define SDL_INIT_VIDEO 0x00000020u
#define SDL_WINDOW_VULKAN UINT64_C(0x0000000010000000)

#define SDL_SYM(n) do { *(void **)(&n)=dlsym(sdl,#n); if(!(n)){fprintf(stderr,"MISSING SDL symbol: %s\n",#n);return 10;} } while(0)
#define VK_SYM(n) do { *(void **)(&n)= (void *)gipa(instance,#n); if(!(n)){fprintf(stderr,"MISSING Vulkan symbol: %s\n",#n);return 20;} } while(0)

static int has_name(const char *const *names,uint32_t n,const char *v){for(uint32_t i=0;i<n;i++)if(!strcmp(names[i],v))return 1;return 0;}
static int has_ext(VkExtensionProperties *p,uint32_t n,const char *v){for(uint32_t i=0;i<n;i++)if(!strcmp(p[i].extensionName,v))return 1;return 0;}
static void say(const char *k,int ok){printf("%-38s %s\n",k,ok?"YES":"NO");}


static int present_one_frame(PFN_vkGetInstanceProcAddr gipa, VkInstance instance,
                             VkPhysicalDevice gpu, VkSurfaceKHR surface, uint32_t family,
                             const VkSurfaceCapabilitiesKHR *caps,
                             PFN_vkGetPhysicalDeviceSurfaceFormatsKHR SurfaceFormats,
                             PFN_vkGetPhysicalDeviceSurfacePresentModesKHR PresentModes) {
  int ok=0;
  VkDevice device=VK_NULL_HANDLE;
  VkSwapchainKHR swapchain=VK_NULL_HANDLE;
  VkCommandPool pool=VK_NULL_HANDLE;
  VkSemaphore acquired=VK_NULL_HANDLE, rendered=VK_NULL_HANDLE;
  VkImage *images=NULL;
  VkSurfaceFormatKHR *formats=NULL;
  VkPresentModeKHR *modes=NULL;
  VkExtensionProperties *devExt=NULL;
  PFN_vkDestroyDevice DestroyDevice=NULL;
  PFN_vkDestroySwapchainKHR DestroySwapchainKHR=NULL;
  PFN_vkDestroyCommandPool DestroyCommandPool=NULL;
  PFN_vkDestroySemaphore DestroySemaphore=NULL;
  uint32_t n=0;
  PFN_vkEnumerateDeviceExtensionProperties EnumDevExt=(PFN_vkEnumerateDeviceExtensionProperties)gipa(instance,"vkEnumerateDeviceExtensionProperties");
  if(!EnumDevExt){puts("Missing vkEnumerateDeviceExtensionProperties");goto done;}
  VkResult r=EnumDevExt(gpu,NULL,&n,NULL);
  if(r!=VK_SUCCESS||!n){printf("Device extension enumeration failed: %d\n",r);goto done;}
  devExt=calloc(n,sizeof(*devExt));
  if(!devExt)goto done;
  r=EnumDevExt(gpu,NULL,&n,devExt);
  if(r!=VK_SUCCESS||!has_ext(devExt,n,VK_KHR_SWAPCHAIN_EXTENSION_NAME)){
    puts("VK_KHR_swapchain unavailable");goto done;
  }
  uint32_t fc=0,pc=0;
  r=SurfaceFormats(gpu,surface,&fc,NULL);
  if(r!=VK_SUCCESS||!fc){printf("Surface format query failed: %d\n",r);goto done;}
  formats=calloc(fc,sizeof(*formats)); if(!formats)goto done;
  r=SurfaceFormats(gpu,surface,&fc,formats);
  if(r!=VK_SUCCESS||!fc){printf("Surface formats retrieval failed: %d\n",r);goto done;}
  r=PresentModes(gpu,surface,&pc,NULL);
  if(r!=VK_SUCCESS||!pc){printf("Present mode query failed: %d\n",r);goto done;}
  modes=calloc(pc,sizeof(*modes)); if(!modes)goto done;
  r=PresentModes(gpu,surface,&pc,modes);
  if(r!=VK_SUCCESS||!pc){printf("Present modes retrieval failed: %d\n",r);goto done;}
  int fifo=0;
  for(uint32_t i=0;i<pc;i++)if(modes[i]==VK_PRESENT_MODE_FIFO_KHR)fifo=1;
  if(!fifo){puts("FIFO present mode unavailable");goto done;}
  if(!(caps->supportedUsageFlags&VK_IMAGE_USAGE_TRANSFER_DST_BIT)){
    puts("Swapchain images do not support TRANSFER_DST; clear/present probe cannot proceed");
    goto done;
  }
  VkExtent2D extent;
  if(caps->currentExtent.width!=UINT32_MAX) extent=caps->currentExtent;
  else {
    extent.width=640; extent.height=480;
    if(extent.width<caps->minImageExtent.width)extent.width=caps->minImageExtent.width;
    if(extent.width>caps->maxImageExtent.width)extent.width=caps->maxImageExtent.width;
    if(extent.height<caps->minImageExtent.height)extent.height=caps->minImageExtent.height;
    if(extent.height>caps->maxImageExtent.height)extent.height=caps->maxImageExtent.height;
  }
  printf("Chosen swapchain extent: %ux%u\n",extent.width,extent.height);
  if(extent.width!=640||extent.height!=480){puts("Display does not accept exact 640x480 extent");goto done;}
  VkSurfaceFormatKHR sf=formats[0];
  if(fc==1&&sf.format==VK_FORMAT_UNDEFINED){sf.format=VK_FORMAT_B8G8R8A8_UNORM;sf.colorSpace=VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;}
  VkCompositeAlphaFlagBitsKHR alpha=VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
  if(!(caps->supportedCompositeAlpha&alpha)){
    const VkCompositeAlphaFlagBitsKHR choices[]={VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR};
    int found=0;
    for(unsigned i=0;i<sizeof(choices)/sizeof(choices[0]);i++)if(caps->supportedCompositeAlpha&choices[i]){alpha=choices[i];found=1;break;}
    if(!found){puts("No supported composite alpha mode");goto done;}
  }
  uint32_t imageCount=caps->minImageCount+1;
  if(caps->maxImageCount&&imageCount>caps->maxImageCount)imageCount=caps->maxImageCount;
  float priority=1.0f;
  VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=family,.queueCount=1,.pQueuePriorities=&priority};
  const char *deviceExts[]={VK_KHR_SWAPCHAIN_EXTENSION_NAME};
  VkDeviceCreateInfo dci={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi,.enabledExtensionCount=1,.ppEnabledExtensionNames=deviceExts};
  PFN_vkCreateDevice CreateDevice=(PFN_vkCreateDevice)gipa(instance,"vkCreateDevice");
  PFN_vkGetDeviceProcAddr GetDeviceProcAddr=(PFN_vkGetDeviceProcAddr)gipa(instance,"vkGetDeviceProcAddr");
  if(!CreateDevice||!GetDeviceProcAddr){puts("Missing vkCreateDevice/vkGetDeviceProcAddr");goto done;}
  r=CreateDevice(gpu,&dci,NULL,&device);
  printf("vkCreateDevice for KHR_swapchain: %d\n",r);
  if(r!=VK_SUCCESS)goto done;
  DestroyDevice=(PFN_vkDestroyDevice)GetDeviceProcAddr(device,"vkDestroyDevice");
  PFN_vkGetDeviceQueue GetDeviceQueue=(PFN_vkGetDeviceQueue)GetDeviceProcAddr(device,"vkGetDeviceQueue");
  PFN_vkCreateSwapchainKHR CreateSwapchainKHR=(PFN_vkCreateSwapchainKHR)GetDeviceProcAddr(device,"vkCreateSwapchainKHR");
  PFN_vkGetSwapchainImagesKHR GetSwapchainImagesKHR=(PFN_vkGetSwapchainImagesKHR)GetDeviceProcAddr(device,"vkGetSwapchainImagesKHR");
  DestroySwapchainKHR=(PFN_vkDestroySwapchainKHR)GetDeviceProcAddr(device,"vkDestroySwapchainKHR");
  PFN_vkCreateCommandPool CreateCommandPool=(PFN_vkCreateCommandPool)GetDeviceProcAddr(device,"vkCreateCommandPool");
  DestroyCommandPool=(PFN_vkDestroyCommandPool)GetDeviceProcAddr(device,"vkDestroyCommandPool");
  PFN_vkAllocateCommandBuffers AllocateCommandBuffers=(PFN_vkAllocateCommandBuffers)GetDeviceProcAddr(device,"vkAllocateCommandBuffers");
  PFN_vkBeginCommandBuffer BeginCommandBuffer=(PFN_vkBeginCommandBuffer)GetDeviceProcAddr(device,"vkBeginCommandBuffer");
  PFN_vkEndCommandBuffer EndCommandBuffer=(PFN_vkEndCommandBuffer)GetDeviceProcAddr(device,"vkEndCommandBuffer");
  PFN_vkCmdPipelineBarrier CmdPipelineBarrier=(PFN_vkCmdPipelineBarrier)GetDeviceProcAddr(device,"vkCmdPipelineBarrier");
  PFN_vkCmdClearColorImage CmdClearColorImage=(PFN_vkCmdClearColorImage)GetDeviceProcAddr(device,"vkCmdClearColorImage");
  PFN_vkCreateSemaphore CreateSemaphore=(PFN_vkCreateSemaphore)GetDeviceProcAddr(device,"vkCreateSemaphore");
  DestroySemaphore=(PFN_vkDestroySemaphore)GetDeviceProcAddr(device,"vkDestroySemaphore");
  PFN_vkAcquireNextImageKHR AcquireNextImageKHR=(PFN_vkAcquireNextImageKHR)GetDeviceProcAddr(device,"vkAcquireNextImageKHR");
  PFN_vkQueueSubmit QueueSubmit=(PFN_vkQueueSubmit)GetDeviceProcAddr(device,"vkQueueSubmit");
  PFN_vkQueuePresentKHR QueuePresentKHR=(PFN_vkQueuePresentKHR)GetDeviceProcAddr(device,"vkQueuePresentKHR");
  PFN_vkQueueWaitIdle QueueWaitIdle=(PFN_vkQueueWaitIdle)GetDeviceProcAddr(device,"vkQueueWaitIdle");
  if(!DestroyDevice||!GetDeviceQueue||!CreateSwapchainKHR||!GetSwapchainImagesKHR||!DestroySwapchainKHR||
     !CreateCommandPool||!DestroyCommandPool||!AllocateCommandBuffers||!BeginCommandBuffer||!EndCommandBuffer||
     !CmdPipelineBarrier||!CmdClearColorImage||!CreateSemaphore||!DestroySemaphore||!AcquireNextImageKHR||
     !QueueSubmit||!QueuePresentKHR||!QueueWaitIdle){puts("Missing required swapchain/device entry point");goto done;}
  VkQueue queue=VK_NULL_HANDLE; GetDeviceQueue(device,family,0,&queue);
  if(!queue){puts("vkGetDeviceQueue returned null");goto done;}
  VkSwapchainCreateInfoKHR sci={.sType=VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,.surface=surface,
    .minImageCount=imageCount,.imageFormat=sf.format,.imageColorSpace=sf.colorSpace,
    .imageExtent=extent,.imageArrayLayers=1,.imageUsage=VK_IMAGE_USAGE_TRANSFER_DST_BIT,
    .imageSharingMode=VK_SHARING_MODE_EXCLUSIVE,.preTransform=caps->currentTransform,
    .compositeAlpha=alpha,.presentMode=VK_PRESENT_MODE_FIFO_KHR,.clipped=VK_TRUE};
  r=CreateSwapchainKHR(device,&sci,NULL,&swapchain);
  printf("vkCreateSwapchainKHR: %d\n",r);
  if(r!=VK_SUCCESS)goto done;
  uint32_t imageN=0; r=GetSwapchainImagesKHR(device,swapchain,&imageN,NULL);
  if(r!=VK_SUCCESS||!imageN){printf("vkGetSwapchainImagesKHR count: %d\n",r);goto done;}
  images=calloc(imageN,sizeof(*images)); if(!images)goto done;
  r=GetSwapchainImagesKHR(device,swapchain,&imageN,images);
  if(r!=VK_SUCCESS){printf("vkGetSwapchainImagesKHR: %d\n",r);goto done;}
  VkCommandPoolCreateInfo pci={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,.queueFamilyIndex=family};
  r=CreateCommandPool(device,&pci,NULL,&pool); printf("vkCreateCommandPool: %d\n",r);
  if(r!=VK_SUCCESS)goto done;
  VkCommandBuffer cmd=VK_NULL_HANDLE;
  VkCommandBufferAllocateInfo cai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=pool,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
  r=AllocateCommandBuffers(device,&cai,&cmd); if(r!=VK_SUCCESS){printf("vkAllocateCommandBuffers: %d\n",r);goto done;}
  VkSemaphoreCreateInfo semi={.sType=VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  r=CreateSemaphore(device,&semi,NULL,&acquired); if(r!=VK_SUCCESS){printf("create acquire semaphore: %d\n",r);goto done;}
  r=CreateSemaphore(device,&semi,NULL,&rendered); if(r!=VK_SUCCESS){printf("create render semaphore: %d\n",r);goto done;}
  uint32_t imageIndex=0;
  r=AcquireNextImageKHR(device,swapchain,5000000000ull,acquired,VK_NULL_HANDLE,&imageIndex);
  printf("vkAcquireNextImageKHR: %d image=%u\n",r,imageIndex);
  if(r!=VK_SUCCESS&&r!=VK_SUBOPTIMAL_KHR)goto done;
  VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
  r=BeginCommandBuffer(cmd,&bi); if(r!=VK_SUCCESS){printf("vkBeginCommandBuffer: %d\n",r);goto done;}
  VkImageSubresourceRange range={.aspectMask=VK_IMAGE_ASPECT_COLOR_BIT,.baseMipLevel=0,.levelCount=1,.baseArrayLayer=0,.layerCount=1};
  VkImageMemoryBarrier toTransfer={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.srcAccessMask=0,.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,
    .oldLayout=VK_IMAGE_LAYOUT_UNDEFINED,.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
    .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
    .image=images[imageIndex],.subresourceRange=range};
  CmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,NULL,0,NULL,1,&toTransfer);
  VkClearColorValue color={.float32={0.025f,0.045f,0.12f,1.0f}};
  CmdClearColorImage(cmd,images[imageIndex],VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&color,1,&range);
  VkImageMemoryBarrier toPresent={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,.dstAccessMask=0,
    .oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,.newLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
    .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
    .image=images[imageIndex],.subresourceRange=range};
  CmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,0,0,NULL,0,NULL,1,&toPresent);
  r=EndCommandBuffer(cmd); if(r!=VK_SUCCESS){printf("vkEndCommandBuffer: %d\n",r);goto done;}
  VkPipelineStageFlags waitStage=VK_PIPELINE_STAGE_TRANSFER_BIT;
  VkSubmitInfo submit={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.waitSemaphoreCount=1,.pWaitSemaphores=&acquired,
    .pWaitDstStageMask=&waitStage,.commandBufferCount=1,.pCommandBuffers=&cmd,.signalSemaphoreCount=1,.pSignalSemaphores=&rendered};
  r=QueueSubmit(queue,1,&submit,VK_NULL_HANDLE); printf("vkQueueSubmit: %d\n",r);
  if(r!=VK_SUCCESS)goto done;
  VkPresentInfoKHR pi={.sType=VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,.waitSemaphoreCount=1,.pWaitSemaphores=&rendered,
    .swapchainCount=1,.pSwapchains=&swapchain,.pImageIndices=&imageIndex};
  r=QueuePresentKHR(queue,&pi); printf("vkQueuePresentKHR: %d\n",r);
  VkResult idle=QueueWaitIdle(queue); printf("vkQueueWaitIdle: %d\n",idle);
  ok=((r==VK_SUCCESS||r==VK_SUBOPTIMAL_KHR)&&idle==VK_SUCCESS);
done:
  if(device){
    if(acquired&&DestroySemaphore)DestroySemaphore(device,acquired,NULL);
    if(rendered&&DestroySemaphore)DestroySemaphore(device,rendered,NULL);
    if(pool&&DestroyCommandPool)DestroyCommandPool(device,pool,NULL);
    if(swapchain&&DestroySwapchainKHR)DestroySwapchainKHR(device,swapchain,NULL);
    if(DestroyDevice)DestroyDevice(device,NULL);
  }
  free(images); free(formats); free(modes); free(devExt);
  printf("SWAPCHAIN_PRESENT_640x480=%s\n",ok?"PASS":"FAIL");
  return ok;
}

int main(void){
 setvbuf(stdout,NULL,_IONBF,0);
 puts("DARKZzz / SDL3 KMSDRM Vulkan presentation probe");
 puts("Target window: 640x480; no permanent system changes");
 void *sdl=dlopen("libSDL3.so.0",RTLD_NOW|RTLD_LOCAL);
 if(!sdl){fprintf(stderr,"FAIL dlopen SDL3: %s\n",dlerror());return 1;}
 PFN_SDL_Init SDL_Init=NULL; PFN_SDL_Quit SDL_Quit=NULL;
 PFN_SDL_CreateWindow SDL_CreateWindow=NULL; PFN_SDL_DestroyWindow SDL_DestroyWindow=NULL;
 PFN_SDL_Vulkan_LoadLibrary SDL_Vulkan_LoadLibrary=NULL; PFN_SDL_Vulkan_UnloadLibrary SDL_Vulkan_UnloadLibrary=NULL;
 PFN_SDL_Vulkan_GetInstanceExtensions SDL_Vulkan_GetInstanceExtensions=NULL;
 PFN_SDL_Vulkan_CreateSurface SDL_Vulkan_CreateSurface=NULL;
 PFN_SDL_GetError SDL_GetError=NULL; PFN_SDL_GetCurrentVideoDriver SDL_GetCurrentVideoDriver=NULL;
 SDL_SYM(SDL_Init); SDL_SYM(SDL_Quit); SDL_SYM(SDL_CreateWindow); SDL_SYM(SDL_DestroyWindow);
 SDL_SYM(SDL_Vulkan_LoadLibrary); SDL_SYM(SDL_Vulkan_UnloadLibrary); SDL_SYM(SDL_Vulkan_GetInstanceExtensions);
 SDL_SYM(SDL_Vulkan_CreateSurface); SDL_SYM(SDL_GetError); SDL_SYM(SDL_GetCurrentVideoDriver);
 setenv("SDL_VIDEODRIVER","kmsdrm",1);
 if(!SDL_Init(SDL_INIT_VIDEO)){fprintf(stderr,"FAIL SDL_Init: %s\n",SDL_GetError());return 2;}
 printf("SDL video driver: %s\n",SDL_GetCurrentVideoDriver?SDL_GetCurrentVideoDriver():"unknown");
 if(!SDL_Vulkan_LoadLibrary(NULL)){fprintf(stderr,"FAIL SDL_Vulkan_LoadLibrary: %s\n",SDL_GetError());SDL_Quit();return 3;}
 SDL_Window *window=SDL_CreateWindow("DARKZzz Vulkan WSI 640x480",640,480,SDL_WINDOW_VULKAN);
 if(!window){fprintf(stderr,"FAIL SDL_CreateWindow: %s\n",SDL_GetError());SDL_Vulkan_UnloadLibrary();SDL_Quit();return 4;}
 uint32_t extCount=0; const char *const *sdlExt=SDL_Vulkan_GetInstanceExtensions(&extCount);
 printf("SDL Vulkan instance extensions: %u\n",extCount);
 for(uint32_t i=0;i<extCount;i++)printf("  %s\n",sdlExt[i]);
 if(!has_name(sdlExt,extCount,VK_KHR_SURFACE_EXTENSION_NAME)||!has_name(sdlExt,extCount,VK_KHR_DISPLAY_EXTENSION_NAME)){
   fprintf(stderr,"FAIL SDL KMSDRM did not request VK_KHR_surface + VK_KHR_display\n");return 5;
 }
 void *vk=dlopen("libvulkan.so.1",RTLD_NOW|RTLD_LOCAL);
 if(!vk){fprintf(stderr,"FAIL dlopen Vulkan: %s\n",dlerror());return 6;}
 PFN_vkGetInstanceProcAddr gipa=(PFN_vkGetInstanceProcAddr)dlsym(vk,"vkGetInstanceProcAddr");
 if(!gipa){fprintf(stderr,"FAIL vkGetInstanceProcAddr\n");return 7;}
 PFN_vkCreateInstance createInstance=(PFN_vkCreateInstance)gipa(VK_NULL_HANDLE,"vkCreateInstance");
 PFN_vkEnumerateInstanceExtensionProperties enumIE=(PFN_vkEnumerateInstanceExtensionProperties)gipa(VK_NULL_HANDLE,"vkEnumerateInstanceExtensionProperties");
 if(!createInstance||!enumIE)return 8;
 uint32_t loaderExtCount=0; enumIE(NULL,&loaderExtCount,NULL);
 VkExtensionProperties *loaderExt=calloc(loaderExtCount?loaderExtCount:1,sizeof(*loaderExt));
 enumIE(NULL,&loaderExtCount,loaderExt);
 const char **enabled=calloc(extCount+1,sizeof(char*)); uint32_t enabledCount=0;
 for(uint32_t i=0;i<extCount;i++)if(has_ext(loaderExt,loaderExtCount,sdlExt[i]))enabled[enabledCount++]=sdlExt[i];
 if(has_ext(loaderExt,loaderExtCount,VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME))enabled[enabledCount++]=VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME;
 printf("Enabled instance extensions: %u\n",enabledCount);
 VkApplicationInfo ai={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.pApplicationName="DARKZzz KMSDRM WSI Probe",.applicationVersion=1,.pEngineName="SDL3",.engineVersion=1,.apiVersion=VK_API_VERSION_1_0};
 VkInstanceCreateInfo ici={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai,.enabledExtensionCount=enabledCount,.ppEnabledExtensionNames=enabled};
 VkInstance instance=VK_NULL_HANDLE; VkResult r=createInstance(&ici,NULL,&instance);
 printf("vkCreateInstance: %d\n",r); if(r!=VK_SUCCESS)return 9;
 PFN_vkGetInstanceProcAddr getProc=(PFN_vkGetInstanceProcAddr)gipa;
 PFN_vkEnumeratePhysicalDevices EnumPhysical=NULL; PFN_vkGetPhysicalDeviceProperties GetProps=NULL;
 PFN_vkGetPhysicalDeviceQueueFamilyProperties GetQueues=NULL; PFN_vkGetPhysicalDeviceSurfaceSupportKHR SurfaceSupport=NULL;
 PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR SurfaceCaps=NULL; PFN_vkGetPhysicalDeviceSurfaceFormatsKHR SurfaceFormats=NULL;
 PFN_vkGetPhysicalDeviceSurfacePresentModesKHR PresentModes=NULL; PFN_vkDestroySurfaceKHR DestroySurface=NULL;
 VK_SYM(EnumPhysical); VK_SYM(GetProps); VK_SYM(GetQueues); VK_SYM(SurfaceSupport); VK_SYM(SurfaceCaps);
 VK_SYM(SurfaceFormats); VK_SYM(PresentModes); VK_SYM(DestroySurface);
 VkSurfaceKHR surface=VK_NULL_HANDLE;
 if(!SDL_Vulkan_CreateSurface(window,instance,NULL,&surface)){fprintf(stderr,"FAIL SDL_Vulkan_CreateSurface: %s\n",SDL_GetError());return 11;}
 say("SDL_Vulkan_CreateSurface",surface!=VK_NULL_HANDLE);
 uint32_t gpuCount=0; r=EnumPhysical(instance,&gpuCount,NULL); printf("Physical devices: %u result=%d\n",gpuCount,r);
 VkPhysicalDevice *gpus=calloc(gpuCount?gpuCount:1,sizeof(*gpus)); EnumPhysical(instance,&gpuCount,gpus);
 int surfaceFound=0, presented=0;
 for(uint32_t g=0;g<gpuCount;g++){
   VkPhysicalDeviceProperties p={0};GetProps(gpus[g],&p);
   printf("GPU[%u]: %s API %u.%u.%u\n",g,p.deviceName,VK_VERSION_MAJOR(p.apiVersion),VK_VERSION_MINOR(p.apiVersion),VK_VERSION_PATCH(p.apiVersion));
   uint32_t qc=0;GetQueues(gpus[g],&qc,NULL);VkQueueFamilyProperties *q=calloc(qc?qc:1,sizeof(*q));GetQueues(gpus[g],&qc,q);
   for(uint32_t qi=0;qi<qc;qi++){
     VkBool32 support=VK_FALSE; VkResult sr=SurfaceSupport(gpus[g],qi,surface,&support);
     printf("Queue[%u] flags=0x%x presentQuery=%d support=%u\n",qi,q[qi].queueFlags,sr,support);
     if(sr==VK_SUCCESS&&support&&(q[qi].queueFlags&VK_QUEUE_GRAPHICS_BIT)){
       VkSurfaceCapabilitiesKHR caps={0};VkResult cr=SurfaceCaps(gpus[g],surface,&caps);
       printf("Surface capabilities: %d current=%ux%u min=%ux%u max=%ux%u images=%u..%u usage=0x%x\n",cr,caps.currentExtent.width,caps.currentExtent.height,caps.minImageExtent.width,caps.minImageExtent.height,caps.maxImageExtent.width,caps.maxImageExtent.height,caps.minImageCount,caps.maxImageCount,caps.supportedUsageFlags);
       uint32_t fc=0;VkResult fr=SurfaceFormats(gpus[g],surface,&fc,NULL);printf("Surface formats: %d count=%u\n",fr,fc);
       uint32_t pc=0;VkResult pr=PresentModes(gpus[g],surface,&pc,NULL);printf("Present modes: %d count=%u\n",pr,pc);
       say("640x480 allowed by extent",(caps.currentExtent.width==640&&caps.currentExtent.height==480) || (caps.currentExtent.width==UINT32_MAX&&640>=caps.minImageExtent.width&&640<=caps.maxImageExtent.width&&480>=caps.minImageExtent.height&&480<=caps.maxImageExtent.height));
       surfaceFound=1;
       presented=present_one_frame(gipa,instance,gpus[g],surface,qi,&caps,SurfaceFormats,PresentModes);
       break;
     }
   }
   free(q);
 }
 free(gpus);
 DestroySurface(instance,surface,NULL);
 PFN_vkDestroyInstance DestroyInstance=(PFN_vkDestroyInstance)gipa(instance,"vkDestroyInstance");
 if(DestroyInstance)DestroyInstance(instance,NULL);
 dlclose(vk);
 SDL_Vulkan_UnloadLibrary();SDL_DestroyWindow(window);SDL_Quit();dlclose(sdl);
 printf("KMSDRM_SURFACE=%s\n",surfaceFound?"PASS":"FAIL");
 printf("KMSDRM_WSI_RESULT=%s\n",presented?"SURFACE_AND_FRAME_PRESENTED":surfaceFound?"SURFACE_ONLY_NO_FRAME":"NO_PRESENT_QUEUE");
 return presented?0:30;
}
