# DARKZzz Vulkan Probe — R36S

Standalone ARM64 probe for the Vulkan loader, ICD, Mali-G31 device, Xenos-relevant feature flags, queue creation, and KHR_display modes.

## Why this is separate

The ArkOS root filesystem is GLIBC 2.30 and its system Vulkan loader is 1.1.114. The probe uses `dlopen("libvulkan.so.1")` and resolves entry points dynamically, so it does not need Vulkan development libraries or headers installed on the handheld. It is built in CI against Debian Buster ARM64 (GLIBC 2.28), keeping the binary ABI below the R36S limit.

## Build

Workflow: `.github/workflows/vulkan-probe-arm64.yml`

The workflow:
1. Fetches Khronos Vulkan-Headers 1.3.290.
2. Uses an ARM64 Debian Buster container under QEMU.
3. Builds a native AArch64 executable against GLIBC 2.28.
4. Checks the resulting GLIBC symbol ceiling.
5. Builds both standalone probes and publishes artifact `darkzzz-vulkan-probe-r36s-arm64`.

The tested compiler sysroot is Debian Buster ARM64; the first successful binary build reported a maximum GLIBC requirement of `GLIBC_2.17`.

No driver or system package is installed on the R36S.

## Run on the R36S

Copy the artifact binary to `/tmp/darkzzz-vulkan-probe`, then run:

```sh
chmod +x /tmp/darkzzz-vulkan-probe
/tmp/darkzzz-vulkan-probe | tee /tmp/darkzzz-vulkan-probe.log
```

To test an alternate ICD without changing global configuration:

```sh
VK_ICD_FILENAMES=/tmp/path/to/icd.json \
VK_DRIVER_FILES=/tmp/path/to/icd.json \
/tmp/darkzzz-vulkan-probe
```

The system loader may honor only one of these variables depending on its version; preserve the default environment for the baseline run.

## SDL3 KMSDRM presentation probe

The second executable, `sdl-kmsdrm-vulkan-probe-r36s`, dynamically loads the R36S's installed SDL3 and Vulkan loader. It requests a 640x480 SDL Vulkan window, obtains SDL's platform instance extensions, creates a Vulkan display surface through SDL's KMSDRM backend, then queries graphics-queue presentation support, surface capabilities, formats and present modes.

Run it only when EmulationStation has been cleanly stopped, because KMSDRM/VK_KHR_display needs control of the display. The test is designed to create and destroy a surface, not to install anything or change persistent system configuration. If SDL cannot initialize the display or the Vulkan ICD does not expose the KMSDRM extensions, it reports the failure and exits.

## What the probe establishes

- Loader version and successful `vkCreateInstance`.
- Physical-device enumeration and GPU identity.
- Reported Vulkan API version and selected core features.
- Device extension inventory, including dynamic rendering, synchronization2, swapchain, fragment interlock, robustness2, custom border color, and extended dynamic state 3.
- Vulkan 1.2/1.3 and extension feature structs where supported.
- Graphics/compute queue families.
- Successful `vkCreateDevice` with Xenos-required core features enabled: vertex pipeline stores/atomics and fragment stores/atomics. Non-solid fill is enabled only if supported; ReXGlue has a solid-fill fallback.
- A combined graphics+compute queue family, required by the Xenos GPU emulation path. Geometry shader, sample-rate shading and non-solid fill are reported as optional/fallback features.
- Explicit `XENOS_CORE_COMPATIBLE=YES/NO` verdict, including the Vulkan 1.3 loader/device API ceiling.
- `VK_KHR_display` display/plane/mode enumeration, including actual display resolution and available modes.

## What it does not establish

- It does not prove that Xenos pipelines/shaders can be created, nor that the device exposes every optional feature/format used by the renderer.
- The first binary does not create a display surface or swapchain. The SDL3 KMSDRM binary creates a display surface and checks presentation support, but does not yet create a swapchain or present pixels.
- It does not validate the old kbase ioctl ABI used by this kernel beyond whether the ICD can enumerate the physical GPU and create a device.
- It does not test Vulkan 1.3 unless the device reports API 1.3 and the 1.3 feature query succeeds.
- A passing core Vulkan test is not a Far Cry 3 gameplay test.

## Display/presentation next gate

If the SDL3 KMSDRM surface probe passes, the next test must create a `VK_KHR_swapchain` at 640x480 (only if the surface reports that extent), acquire an image, clear it, submit and present one frame, then destroy the surface and restore EmulationStation. The present probe must be run with EmulationStation stopped so the display is not concurrently owned.

If the ICD exposes only X11/Wayland WSI, it is not directly usable by the current SDL KMSDRM launcher without a separate WSI integration.

## Safety

- Run from `/tmp`; no root required if device permissions permit.
- Does not install, replace, or delete system libraries.
- Does not alter kernel modules, display mode, or EmulationStation.
- Keep the first hardware run read-only; do not attempt KMS master acquisition until the display-surface test is explicitly prepared.
