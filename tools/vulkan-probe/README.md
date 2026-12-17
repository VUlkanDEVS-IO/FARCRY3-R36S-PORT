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
5. Publishes artifact `darkzzz-vulkan-probe-r36s-arm64`.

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

## What the probe establishes

- Loader version and successful `vkCreateInstance`.
- Physical-device enumeration and GPU identity.
- Reported Vulkan API version and selected core features.
- Device extension inventory, including dynamic rendering, synchronization2, swapchain, fragment interlock, robustness2, custom border color, and extended dynamic state 3.
- Vulkan 1.2/1.3 and extension feature structs where supported.
- Graphics/compute queue families.
- Successful `vkCreateDevice` with a graphics queue and queue retrieval.
- `VK_KHR_display` display/plane/mode enumeration, including actual display resolution and available modes.

## What it does not establish

- It does not prove that Xenos pipelines/shaders can be created.
- It does not create a display surface or swapchain and does not present pixels.
- It does not validate the old kbase ioctl ABI used by this kernel beyond whether the ICD can enumerate the physical GPU and create a device.
- It does not test Vulkan 1.3 unless the device reports API 1.3 and the 1.3 feature query succeeds.
- A passing core Vulkan test is not a Far Cry 3 gameplay test.

## Display/presentation next gate

If `VK_KHR_display` and display modes are exposed, the next test must:
1. Query display plane properties and capabilities.
2. Create a `VkDisplaySurfaceKHR` on the selected plane.
3. Verify queue presentation support.
4. Create a `VK_KHR_swapchain` with a 640x480 extent only if the display reports that mode (or a supported compatible extent).
5. Acquire, clear, submit and present a frame; restore EmulationStation after the test.

If the ICD exposes only X11/Wayland WSI, it is not directly usable by the current SDL KMSDRM launcher without a separate WSI integration.

## Safety

- Run from `/tmp`; no root required if device permissions permit.
- Does not install, replace, or delete system libraries.
- Does not alter kernel modules, display mode, or EmulationStation.
- Keep the first hardware run read-only; do not attempt KMS master acquisition until the display-surface test is explicitly prepared.
