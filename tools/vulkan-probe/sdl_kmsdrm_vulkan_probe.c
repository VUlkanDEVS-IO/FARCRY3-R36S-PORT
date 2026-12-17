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
 int passed=0;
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
       passed=1;break;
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
 printf("KMSDRM_WSI_RESULT=%s\n",passed?"SURFACE_AND_PRESENT_SUPPORT":"NO_PRESENT_QUEUE");
 return passed?0:30;
}
