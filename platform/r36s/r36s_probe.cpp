#include <dlfcn.h>
#include <sys/auxv.h>
#include <sys/sysinfo.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

#if defined(__aarch64__) && __has_include(<asm/hwcap.h>)
#include <asm/hwcap.h>
#endif

namespace {

bool exists(const char* path) {
    return ::access(path, F_OK) == 0;
}

std::string first_matching_line(const char* path, std::string_view key) {
    std::ifstream input(path);
    std::string line;
    while (std::getline(input, line)) {
        if (line.rfind(key, 0) == 0) {
            const auto colon = line.find(':');
            if (colon != std::string::npos) {
                auto value = line.substr(colon + 1);
                const auto first = value.find_first_not_of(" \t");
                return first == std::string::npos ? std::string{} : value.substr(first);
            }
            return line;
        }
    }
    return "unknown";
}

void print_presence(const char* label, const char* path) {
    std::cout << label << '=' << (exists(path) ? "yes" : "no") << '\n';
}

std::string version_string(uint32_t version) {
    std::ostringstream out;
    out << ((version >> 22) & 0x7f) << '.'
        << ((version >> 12) & 0x3ff) << '.'
        << (version & 0xfff);
    return out.str();
}

void probe_vulkan() {
    using VkResult = int32_t;
    using VkInstance = void*;
    using VkPhysicalDevice = void*;

    struct VkApplicationInfo {
        uint32_t sType;
        const void* pNext;
        const char* pApplicationName;
        uint32_t applicationVersion;
        const char* pEngineName;
        uint32_t engineVersion;
        uint32_t apiVersion;
    };
    struct VkInstanceCreateInfo {
        uint32_t sType;
        const void* pNext;
        uint32_t flags;
        const VkApplicationInfo* pApplicationInfo;
        uint32_t enabledLayerCount;
        const char* const* ppEnabledLayerNames;
        uint32_t enabledExtensionCount;
        const char* const* ppEnabledExtensionNames;
    };

    constexpr uint32_t kApplicationInfo = 0;
    constexpr uint32_t kInstanceCreateInfo = 1;
    constexpr uint32_t kApiVersion10 = (1u << 22);

    void* loader = ::dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!loader) {
        loader = ::dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    }
    if (!loader) {
        std::cout << "vulkan_loader=no\n";
        std::cout << "vulkan_instance=no\n";
        std::cout << "vulkan_physical_devices=0\n";
        return;
    }

    std::cout << "vulkan_loader=yes\n";
    using EnumerateVersion = VkResult (*)(uint32_t*);
    using CreateInstance = VkResult (*)(const VkInstanceCreateInfo*, const void*, VkInstance*);
    using DestroyInstance = void (*)(VkInstance, const void*);
    using EnumerateDevices = VkResult (*)(VkInstance, uint32_t*, VkPhysicalDevice*);

    const auto enumerate_version =
        reinterpret_cast<EnumerateVersion>(::dlsym(loader, "vkEnumerateInstanceVersion"));
    const auto create_instance =
        reinterpret_cast<CreateInstance>(::dlsym(loader, "vkCreateInstance"));
    const auto destroy_instance =
        reinterpret_cast<DestroyInstance>(::dlsym(loader, "vkDestroyInstance"));
    const auto enumerate_devices =
        reinterpret_cast<EnumerateDevices>(::dlsym(loader, "vkEnumeratePhysicalDevices"));

    uint32_t api_version = kApiVersion10;
    if (enumerate_version && enumerate_version(&api_version) != 0) {
        api_version = kApiVersion10;
    }
    std::cout << "vulkan_loader_api=" << version_string(api_version) << '\n';

    if (!create_instance || !destroy_instance || !enumerate_devices) {
        std::cout << "vulkan_instance=no (required loader symbols missing)\n";
        std::cout << "vulkan_physical_devices=0\n";
        ::dlclose(loader);
        return;
    }

    const VkApplicationInfo app_info{
        kApplicationInfo, nullptr, "R36S platform probe", 1,
        "FARCRY3-R36S-PORT", 1, api_version
    };
    const VkInstanceCreateInfo create_info{
        kInstanceCreateInfo, nullptr, 0, &app_info, 0, nullptr, 0, nullptr
    };
    VkInstance instance = nullptr;
    const VkResult create_result = create_instance(&create_info, nullptr, &instance);
    if (create_result != 0 || !instance) {
        std::cout << "vulkan_instance=no (VkResult=" << create_result << ")\n";
        std::cout << "vulkan_physical_devices=0\n";
        ::dlclose(loader);
        return;
    }

    uint32_t count = 0;
    const VkResult enumerate_result = enumerate_devices(instance, &count, nullptr);
    std::cout << "vulkan_instance=yes\n";
    std::cout << "vulkan_enumerate_result=" << enumerate_result << '\n';
    std::cout << "vulkan_physical_devices=" << (enumerate_result == 0 ? count : 0) << '\n';

    destroy_instance(instance, nullptr);
    ::dlclose(loader);
}

}  // namespace

int main() {
    struct utsname uts {};
    if (::uname(&uts) == 0) {
        std::cout << "sysname=" << uts.sysname << '\n';
        std::cout << "release=" << uts.release << '\n';
        std::cout << "machine=" << uts.machine << '\n';
    }

    struct sysinfo memory {};
    if (::sysinfo(&memory) == 0) {
        const uint64_t unit = memory.mem_unit;
        std::cout << "ram_total_mib=" << (uint64_t(memory.totalram) * unit) / (1024 * 1024) << '\n';
        std::cout << "ram_free_mib=" << (uint64_t(memory.freeram) * unit) / (1024 * 1024) << '\n';
        std::cout << "ram_available_including_cache_mib="
                  << (uint64_t(memory.freeram + memory.bufferram) * unit) / (1024 * 1024) << '\n';
    }

    std::cout << "cpu_count_online=" << ::sysconf(_SC_NPROCESSORS_ONLN) << '\n';
    std::cout << "cpu_model=" << first_matching_line("/proc/cpuinfo", "model name") << '\n';
    if (first_matching_line("/proc/cpuinfo", "Hardware") == "unknown") {
        std::cout << "cpu_hardware=" << first_matching_line("/proc/cpuinfo", "Processor") << '\n';
    } else {
        std::cout << "cpu_hardware=" << first_matching_line("/proc/cpuinfo", "Hardware") << '\n';
    }

#if defined(__aarch64__) && defined(HWCAP_ASIMD)
    std::cout << "cpu_asimd_neon=" << ((::getauxval(AT_HWCAP) & HWCAP_ASIMD) ? "yes" : "no") << '\n';
#else
    std::cout << "cpu_asimd_neon=unknown\n";
#endif

    print_presence("drm_card0", "/dev/dri/card0");
    print_presence("drm_renderD128", "/dev/dri/renderD128");
    print_presence("kernel_panfrost", "/sys/module/panfrost");
    print_presence("kernel_mali_kbase", "/sys/module/mali_kbase");
    print_presence("vulkan_icd_dir", "/usr/share/vulkan/icd.d");
    print_presence("sdl3_library", "/usr/lib/libSDL3.so.0");
    print_presence("sdl3_library_usr_local", "/usr/local/lib/libSDL3.so.0");

    std::cout << "session_display=" << (std::getenv("DISPLAY") ? std::getenv("DISPLAY") : "") << '\n';
    std::cout << "session_wayland=" << (std::getenv("WAYLAND_DISPLAY") ? std::getenv("WAYLAND_DISPLAY") : "") << '\n';
    std::cout << "sdl_videodriver=" << (std::getenv("SDL_VIDEODRIVER") ? std::getenv("SDL_VIDEODRIVER") : "") << '\n';

    probe_vulkan();
    return 0;
}
