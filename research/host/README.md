# Linux presentation on a hybrid laptop

The important clock starts when the pilot moves a control. A GPU render timestamp ends well before light reaches the panel. This investigation keeps CPU pacing, GPU work, presentation requests and actual refresh separate.

## 1. Which GPU can present this window?

A read-only check on 2026-12-26 found Ubuntu 24.04.5, kernel 7.0.0-56, GNOME 46 Wayland, SDL 2.30.0 and NVIDIA 595.112.07. AMD's Radeon 780M drove the 2880 × 1800 internal panel (120 Hz, scale 2). The RTX 4060 Laptop GPU drove a 2560 × 1440 external primary (144 Hz, scale 1). PRIME was on demand. A device index or the default PRIME selection alone cannot tell us which device can present the game's surface.

[SDL's Vulkan surface contract](https://wiki.libsdl.org/SDL2/SDL_Vulkan_CreateSurface) requires [window-specific instance extensions](https://wiki.libsdl.org/SDL2/SDL_Vulkan_GetInstanceExtensions). The game asks SDL for these, creates an instance, creates the surface and then ranks devices. Offscreen tests still create an instance without any window system extensions. On a Wayland session the [SDL 2.30 driver preference list](https://github.com/libsdl-org/SDL/blob/release-2.30.0/src/video/SDL_video.c#L435-L480) tries native Wayland before X11. An explicit [SDL_VIDEODRIVER](https://wiki.libsdl.org/SDL2/SDL_HINT_VIDEODRIVER) choice wins.

[Presentation support is per queue family and surface](https://docs.vulkan.org/refpages/latest/refpages/source/vkGetPhysicalDeviceSurfaceSupportKHR.html). Discrete GPUs have first preference among Vulkan 1.3 devices with the engine features, a graphics and compute queue, a presentation queue, swapchain support and a transfer destination in the game's SDR color path. A shared queue is preferred, followed by a separate presentation queue on the same device. The previously supported `FLY_GPU` substring filter still applies. [Vulkan WSI rules](https://docs.vulkan.org/spec/latest/chapters/VK_KHR_surface/wsi.html) allow Wayland to leave extent selection to the client. A window size in logical units can be wrong by a factor of two on each axis. We use [SDL_Vulkan_GetDrawableSize](https://wiki.libsdl.org/SDL2/SDL_Vulkan_GetDrawableSize) for drawable pixels and honor fixed surface dimensions when specified.

Initial validation used private Weston 13 headless EGL and Xvfb with Openbox. Both selected queue family 0 on the RTX. A forced Radeon on Weston reported 1422 × 826 drawable pixels at 711 × 413 logical units and scale 2. A forced llvmpipe on Xvfb worked without the optional present wait feature. A filter matching no device failed with a diagnostic. The offscreen readback test still checked 6,224,052 bytes on the RTX. No separate-family hardware or physical panel latency was tested.

## 2. How many image surfaces, and which present mode?

[The present mode specification](https://docs.vulkan.org/refpages/latest/refpages/source/VkPresentModeKHR.html) gives mailbox a single replaceable pending image. For fast flight this avoids queuing stale views and lets a sufficiently fast GPU produce more frames than the output refresh. Wayland requires mailbox. On another window system the fallback is immediate, which can tear, then the universally supported FIFO. Selecting v-sync explicitly requests FIFO. The newer [FIFO latest-ready proposal](https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_present_mode_fifo_latest_ready.html) becomes most useful with presentation timestamps. This engine does not schedule future images and favors mailbox's continuous image recycling.

The [Khronos swapchain image study](https://docs.vulkan.org/samples/latest/samples/performance/swapchain_images/README.html) describes the throughput cliff of double buffering with missed deadlines. Here the two render slots are independent of presentation image count. Initial requests were four mailbox images or three otherwise, clamped to surface limits. The accelerated Xwayland test in section 12 later raised the immediate-mode request to four. Resource arrays use the driver's returned count. On the RTX, isolated Weston returned four RGBA8 images and mailbox. Xvfb returned three BGRA8 images and immediate mode. The Radeon returned four RGBA8 images on Weston and llvmpipe returned four BGRA8 images on Xvfb. The zero-size case waits for a successful reconfiguration. A [retired swapchain](https://docs.vulkan.org/refpages/latest/refpages/source/VkSwapchainCreateInfoKHR.html) is discarded even when replacement creation fails.

## 3. Can the panel-facing path preserve the renderer's colors?

The final compute pass outputs display-encoded RGBA8 UNORM. [Blitting to an sRGB image applies encoding](https://docs.vulkan.org/refpages/latest/refpages/source/vkCmdBlitImage.html), which would encode those values twice. The selected surface uses an UNORM format in the nonlinear sRGB color space. In the transfer path, matching RGBA8 surfaces take a [raw Vulkan copy](https://docs.vulkan.org/refpages/latest/refpages/source/vkCmdCopyImage.html) at native size. The BGRA fallback uses a nearest blit to exchange channels. Only a size mismatch requests linear filtering. A display-encoded bilinear upscale is a fast fallback during resize or when rendering below native resolution. It does not reconstruct missing detail. A surface with no matching UNORM presentation path is explicitly rejected.

A separate pixel probe generated the following bytes in the game and read the private compositor's output through XGetImage or Weston capture. For each pixel at x, y the red channel was floor(255 x / (width − 1)), green was floor(241 y / (height − 1)), blue was (17 x + 23 y) mod 256, and alpha was 255. This distinguishes orientation, red/blue exchange and a second color encoding.

| Isolated surface | Source → destination | Maximum absolute error |
| --- | --- | --- |
| RTX Weston, RGBA8 | 1600 × 900 native | 0 / 255, every RGB channel |
| RTX Xvfb, BGRA8 | 721 × 441 native | 0 / 255, every RGB channel |
| RTX Weston, RGBA8 | 800 × 450 → 1600 × 900 | 1 / 255, red and green ramps |
| RTX Xvfb, BGRA8 | 360 × 220 → 721 × 441 | 1 / 255, red and green ramps |

The rapidly wrapping blue signal is excluded from the scaled ramp test. The tests stop at compositor pixels. They cannot establish calibration, panel response, refresh timing or what a photo of a real monitor would look like.

## 4. Can two command buffers safely feed a variable number of images?

The [Khronos presentation semaphore guide](https://docs.vulkan.org/guide/latest/swapchain_semaphore_reuse.html) distinguishes rendering completion from consumption by the display system. Acquire semaphores belong to the two CPU frame slots. Present semaphores belong to individual swapchain images. [Presentation fences](https://docs.vulkan.org/refpages/latest/refpages/source/VkSwapchainPresentFenceInfoKHR.html) from [EXT_swapchain_maintenance1](https://docs.vulkan.org/refpages/latest/refpages/source/VK_EXT_swapchain_maintenance1.html) protect retirement when supported. On older drivers the common queue-idle fallback has the limitation documented in that guide. There is no queue-idle operation during steady rendering.

The first swapchain transition is ordered with the wait at the transfer stage following [the semaphore dependency examples](https://docs.vulkan.org/guide/latest/synchronization_examples.html). The release also has a transfer execution scope before signaling completion. An initial empty destination scope triggered a present-after-write report from the local 1.3.275 layer, a pattern discussed in [Vulkan Validation Layers #7479](https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/7479). Keeping an explicit overlapping execution stage resolves it without disabling validation. Bounded [acquisition](https://docs.vulkan.org/refpages/latest/refpages/source/vkAcquireNextImageKHR.html) lets the event loop run when no image is available. Suboptimal images are still consumed. [Out-of-date and lost surface results](https://docs.vulkan.org/refpages/latest/refpages/source/vkQueuePresentKHR.html) trigger replacement on the next acquisition.

Ninety-six-frame smoke runs passed synchronization validation on NVIDIA with both Weston shells and Xvfb, AMD on Weston at scale 2 and llvmpipe on Xvfb. The sequence included FIFO transitions, desktop fullscreen, resize, a scaled blit, two alternating slots and teardown after an acquired image without submission.

## 5. Does writing straight to the acquired image help?

A full-size RGBA8 copy reads and writes four bytes per pixel. At 2560 × 1440 that is 29,491,200 logical bytes per frame or 8.85 GB/s at 300 submissions per second. Actual DRAM and PCIe transfers depend on caches, compression and the compositor. The [Khronos compute example](https://github.com/KhronosGroup/Vulkan-Samples/blob/main/samples/performance/async_compute/README.adoc) motivates merging a native-resolution composite and final store. Here both the static print pass and the temporal resolve already compute an opaque, display-encoded color. Neither needs the encoded result as input for the following frame.

The display uses [Vulkan storage images](https://docs.vulkan.org/guide/latest/storage_image_and_texel_buffers.html) when the native image accepts storage and transfer usage. [SPIR-V format compatibility](https://docs.vulkan.org/spec/latest/appendices/spirvenv.html#spirvenv-format-type-matching) restricts the portable Rgba8 shader declaration to R8G8B8A8_UNORM. A partial extent, a capture request, or unavailable storage views select the offscreen path automatically. Both routes use the same shader. The HDR history stays independent of swapchain image order. `prepareDisplay` writes only the selected final pass's descriptor for the fence-complete frame slot. A direct frame waits on the acquired image at compute, transitions it from discarded contents to general, writes once, then transitions to presentation. A transfer frame waits at transfer. The ordinary offscreen image remains allocated for fallback and capture. It costs 14.75 MB at 2560 × 1440 before memory alignment.

We compared matching inputs with `print.comp` on spatially varied RGBA16F data. Each A–B–B–A run used copy, direct store, direct store, copy, with a warmup before every block. The numbers below are ranges of block medians from the first working prototype, GPU timestamps spanning the final compute and copy or release. All are milliseconds at 2560 × 1440. Each block logged zero ordinary application C++ new/new[] calls during measurement. These counts exclude driver/SDL shared libraries, other threads and allocator interfaces such as malloc.

| Render GPU → Weston GL | Frames per block + warmup | Copy p50 | Direct p50 | Direct p95 |
| --- | ---: | ---: | ---: | ---: |
| RTX → RTX | 600 + 120 | .249–.252 | .187–.189 | .233–.236 |
| RTX → 780M | 120 + 30 | .241–.241 | .168–.170 | .215–.217 |
| 780M → 780M | 240 + 60 | 1.205–1.224 | .702–.724 | .775–.808 |
| 780M → RTX | 300 + 60 | 1.497–1.557 | .864–.886 | 1.067–1.077 |

The direct store removes a real pass. These numbers do not predict the entire game frame time. In particular, the RTX rendering to an AMD compositor still spent about 1.8 ms in submission and presentation at the median. Cross-device presentation can dominate final-pass optimization. An initial forced PRIME test was discarded because the test compositor advertised a different render node from its GL renderer and stalled. Selecting Mesa surfaceless EGL directly made both the renderer and render node agree. A read-only session probe found NVIDIA's render node was the live compositor's DMA-BUF main device at the time. The two isolated EGL configurations model possible routes. They cannot establish actual cross-device traffic for a particular desktop placement.

## 6. Can BGRA-only surfaces eliminate the channel-converting pass?

Yes, where the device advertises support for both formats. The final compute pass can let the image view perform the channel mapping. First require a BGRA8 surface with storage usage, the two [without-format device features](https://docs.vulkan.org/spec/latest/chapters/features.html), and the [per-format storage, read and write bits](https://docs.vulkan.org/refpages/latest/refpages/source/VkFormatFeatureFlagBits2.html) on **both** BGRA8 and RGBA8. Read support allows an overlay to read the just-rendered image. The RGBA8 check ensures the same pipeline can switch to a capture. The additional shader build uses an Unknown SPIR-V image format. The typed build remains the default on ordinary RGBA surfaces and on headless, unknown or incomplete configurations. A low-level image format check still verifies the actual resolution and combined usage at swapchain creation.

In a forced BGRA8 prototype, the 2560 × 1440 test from section 5 produced the following GPU times. The control was an RGBA8 store followed by a channel-converting blit. The sample sizes differ because the two chips have very different throughput. All blocks reported zero ordinary application C++ allocations.

| Render GPU → Weston GL | Frames per block + warmup | Blit p50 | Direct p50 | Direct p95 |
| --- | ---: | ---: | ---: | ---: |
| RTX → RTX | 340 + 90 | .261–.266 | .186–.187 | .225–.229 |
| 780M → 780M | 140 + 30 | 1.168–1.199 | .705–.708 | .771–.780 |

Repeating the control on the conventional RGBA8 presentation path produced .248 ms for the raw copy route and .186–.187 ms direct on the RTX. No evidence warranted switching a surface that already supports RGBA8 to BGRA8.

The integrated test uses an odd 257 × 131 image, changes the live descriptor between a direct target, capture target and mismatched extent, and compares 673,340 bytes to a reference through a reused frame slot. A BGRA readback is put into logical RGBA order first. Equality held for RGBA8 on the RTX with Weston and for BGRA8 on both RTX and llvmpipe with Xvfb. All three also passed the 100-request synchronization validation sequence with a resizable desktop, including 40 direct and 54 scaled presentations. Xvfb has no DRI3 here. Its throughput is unsuitable as a proxy for an accelerated X11 desktop.

## 7. Which timing measures visible frames?

The optional `host-flight` test flies a deterministic pass with a banking Wyvern over terrain adapted from © Kartverket under CC BY 4.0, using the same Vulkan renderer and swapchain as the game. Contains modified Copernicus Sentinel data 2018. See [asset sources](../../assets/SOURCES.md). It advances the camera and rotors by 1/180 second per submission, independent of CPU scheduling. It excludes live input, dynamics and audio. GNU linker wrappers time the CPU duration of submission and presentation without adding per-call clocks to production. The GPU clock ends before any compositor rendering or screen scanout. CPU acquisition includes event pumping and any retries. CPU and GPU intervals can overlap.

The `host-feedback` variant requests [Wayland presentation feedback](https://wayland.app/protocols/presentation-time) on the [SDL native surface](https://wiki.libsdl.org/SDL2/SDL_GetWindowWMInfo). The simulated sample time is taken after acquisition using the clock domain advertised by the compositor. Feedback is attached immediately before each presentation. After GPU drain the benchmark flushes an independent Wayland callback queue. A superseded commit contributes to the submitted total and has no visibility timestamp. Unresolved requests are reported separately after a 200 ms grace period. The instrumented version adds protocol traffic and is kept out of the ordinary throughput test.

A private Weston 13 headless EGL output reported 16.667 ms refresh, yet consecutive presentation timestamps typically differed by 25.3 ms. One 150-request RTX run produced 15 visible commits, no pending replies and 20.05 ms median sample-to-compositor delay. Its flags contained no hardware timing guarantee. A presentation request rate of several hundred per second therefore cannot be reported as a physical panel frame rate or used to infer input-to-photon latency.

## 8. Should presentation run on a worker?

[Queue presentation may block the host](https://docs.vulkan.org/refpages/latest/refpages/source/vkQueuePresentKHR.html). Both [acquisition](https://docs.vulkan.org/refpages/latest/refpages/source/vkAcquireNextImageKHR.html) and [presentation](https://docs.vulkan.org/refpages/latest/refpages/source/VkPresentInfoKHR.html) impose synchronization requirements on the swapchain. A private trial tried acquiring the next image with a zero timeout and a spare semaphore immediately before sending the current presentation to a worker. It serialized all calls that touched the same queue or swapchain and kept at most one worker request outstanding. The comparison used 1920 × 1080 direct rendering into NVIDIA Weston with 225 measured and 45 warmup requests per block, two CPU threads on one physical core, and the same feedback probe. Values are ranges of block medians for the synchronous–worker–worker–synchronous order.

| Four swapchain images | Submissions/s | CPU frame p50, ms | Sample to compositor p50, ms |
| --- | ---: | ---: | ---: |
| Existing synchronous queue | 401–495 | 1.44–2.09 | 19.2–21.5 |
| Same queue with a worker | 122–134 | 6.79–7.39 | 29.1–30.0 |

Only 136 of 270 speculative acquisitions succeeded in each four-image worker run. Five and six images improved that to 181 and 203 successes, with 208 and 169 submissions/s respectively. Each additional 1080p image costs at least 8.29 MB of raw storage. The driver also exposed a second graphics queue. Routing presentation to that queue triggered unresolved synchronization validation reports even without a worker, so those timings were excluded. The shared queue won on the target machine and was retained. No worker, speculative acquire, or extra spare image is required in the game.

## 9. Can the v-sync key avoid rebuilding every image?

[Per-mode capabilities](https://docs.vulkan.org/refpages/latest/refpages/source/VkSurfacePresentModeKHR.html) can give different minimum and maximum image counts on the same display. The standalone query on Wayland found that NVIDIA permitted 2–8 images for both mailbox and FIFO. The Radeon specified at least four for mailbox and three for FIFO. NVIDIA X11 allowed immediate and FIFO with 2–8. The engine requests [compatible mode lists](https://docs.vulkan.org/refpages/latest/refpages/source/VkSurfacePresentModeCompatibilityKHR.html) in both directions. A missing extension, missing entry point, incompatible pair or incompatible count keeps the replacement path. A switchable four-image mailbox swapchain can start in either mode, preserving the allocation across toggles. A non-switchable FIFO swapchain still requests three when allowed.

The engine now declares the [pair at creation](https://docs.vulkan.org/refpages/latest/refpages/source/VkSwapchainPresentModesCreateInfoKHR.html). A change attaches [the selected mode](https://docs.vulkan.org/refpages/latest/refpages/source/VkSwapchainPresentModeInfoKHR.html) to the next presentation, where it remains active until changed again. The ordinary steady-state call carries no mode-change structure. Fullscreen and real size changes still re-check the surface and replace stale images when needed.

An isolated 1600 × 900 RTX Wayland run used one warmup, 25 pairs of toggles, and the same final compute pass. The control hid the optional capability query in the test executable. The clock starts before the toggle and ends at successful image acquisition. Counts include the initial swapchain and exclude initial application allocations. Times are milliseconds.

| Path | Swapchains | C++ allocations | To FIFO p50 / p95 | Back to mailbox p50 / p95 |
| --- | ---: | ---: | ---: | ---: |
| Forced recreation | 51 | 150 | 5.184 / 6.931 | 6.034 / 8.875 |
| Compatible modes | 1 | 0 | .020 / .033 | .011 / .015 |

This is a measurement of reconfiguration cost. An intentionally unrealistic toggle on every frame took 620 ms total in the compatible run and 346 ms in the recreation run. Mode changes on the same swapchain preserve outstanding FIFO requests under [the WSI transition rules](https://docs.vulkan.org/spec/latest/chapters/VK_KHR_surface/wsi.html). The API gives no guarantee that rapid alternation will increase presentation rate. Validation passed in separate repeated-switch trials on NVIDIA Wayland, NVIDIA X11 and Radeon Wayland.

## 10. How far ahead should FIFO queue?

Where [present IDs](https://docs.vulkan.org/refpages/latest/refpages/source/VkPresentIdKHR.html) and [present waits](https://docs.vulkan.org/refpages/latest/refpages/source/vkWaitForPresentKHR.html) are available, the host waits before acquiring an image that would put more than two FIFO requests outstanding. A 12 ms timeout returns to the caller to handle events, including quit and resize. Without these extensions normal acquisition and the two render slots provide backpressure. Image count, render slots and outstanding presentation limits serve different purposes.

For an isolated test, the wait target was changed from the second most recent FIFO ID to the last ID. The following intervals are medians, in milliseconds. Each FIFO block measured 48 compositor callbacks after 7 warmup requests, with all 48 commits reaching the compositor. The RTX rendered the full flight scene at 1920 × 1080 and the Radeon at 1600 × 900. On the first row the range covers two blocks per setting in 2–1–1–2 order. The other rows are one block each.

| Weston GL configuration | Age, 2 outstanding | Age, 1 outstanding | Cadence, 2 outstanding | Cadence, 1 outstanding |
| --- | ---: | ---: | ---: | ---: |
| RTX, default repaint window | 50.38–50.43 | 25.13–25.15 | 25.23–25.25 | 25.22–25.22 |
| RTX, 16 ms repaint window | 34.35 | 20.18 | 17.22 | 20.37 |
| 780M, 16 ms repaint window | 34.98 | 17.73 | 17.37 | 17.90 |

The one-request cap improved sample age. It also exposed the application to a tighter compositor deadline. On the Radeon, cadence p95 rose from 18.51 to 21.22 ms. We retained the two-request limit for the explicit smooth FIFO option. Mailbox remains the default for fresh input. In a separate default-Weston run at 1080p the RTX submitted 470 mailbox updates at 305/s with the feedback probe enabled. The compositor used 61 at a median age of 22.52 ms. These are isolated software-output results. Real refresh, VRR, compositor scheduling and the cost of the scene can all change the tradeoff. [Vulkan present timing](https://docs.vulkan.org/refpages/latest/refpages/source/VK_EXT_present_timing.html) documents this variability. [NVIDIA low latency 2](https://docs.vulkan.org/refpages/latest/refpages/source/VK_NV_low_latency2.html) offers vendor-specific delayed sampling. The current measurements do not justify adding a vendor-specific sleep to the live flight loop.

## 11. Is a fourth image worth its memory?

A private build varied only the requested swapchain image count at 1920 × 1080, mailbox, direct display, two render slots. Four display images cost 33.18 MB before alignment, three 24.88 MB. One more surface costs 14.75 MB at 2560 × 1440. The HDR scene, depth, histories, fallback and driver-internal surfaces are additional. These are byte counts for uncompressed texels.

On NVIDIA Weston the 4–3–3–4 trial used 170 requests plus 30 warmup per block, pinned to CPU 14. Four images gave 559–615 submissions/s and 15–17 µs median acquisition. Three gave 529–585 submissions/s and 20–30 µs. Median age of visible commits overlapped closely at 18.3–18.9 ms. Only 12–14 commits were visible per block. A short two-image sanity check still ran at 516 submissions/s on this particular software output, though median acquisition rose to 57 µs. An immediate-mode trial at four images gave 522 submissions/s and 18.9 ms median visible age over 15 commits.

The mixed path does not show the same ordering. With RTX rendering and Radeon Weston, 3–4–4–3 trials of 160 requests plus 34 warmup gave 385–394 submissions/s with three and 330–389 with four. Native Radeon rendering requires at least four mailbox images for dynamic mode switching. The native RTX result and Radeon requirements support the four-image default. The measurements do not support forcing the same image count on a surface with different limits, or selecting the rendering GPU solely by device enumeration order.

## 12. What happens on accelerated X11?

[Xwayland](https://manpages.ubuntu.com/manpages/noble/man1/Xwayland.1.html) is an X server that itself runs as a Wayland client. [NVIDIA documents additional requirements for acceleration](https://download.nvidia.com/XFree86/Linux-x86_64/595.112.07/README/xwayland.html). The private test launched Xwayland 23.2.6 as a single 1600 × 900 root window under Weston, with Openbox inside. DRI3, X Present and renderD129 were present. This exercises an accelerated X11 swapchain while avoiding any changes to the live desktop. It is a different configuration from a desktop compositor integrating individual Xwayland windows.

With a 1280 × 720 client, 270 requests and 42 warmup, a Wayland–Xwayland–Xwayland–Wayland trial produced 490–620 native Wayland requests/s versus 172–173 on Xwayland with three images. GPU p50 was 1.08–1.09 ms versus 1.10–1.11 ms. The large difference appeared in image acquisition, with native p95 below .040 ms and Xwayland p95 at 12.45–12.99 ms. Additional trials requesting 3, 4, 5, 6, 8 and 3 images gave 174, 224, 274, 311, 381 and 175 requests/s respectively. These were immediate presentations with 160 requests and 30 warmup per trial.

To check whether faster submission meant fresher content, a separate X connection subscribed to [Present notifications](https://manpages.debian.org/trixie/libxpresent-dev/XPresentSelectInput.3.en.html). [The X Present protocol](https://sources.debian.org/src/xorgproto/2025.1-1/presentproto.txt) describes copies, flips, skips and the media stream counter (MSC). The driver used a contiguous series of client serial numbers. Events sometimes arrived out of order. Estimates assume sequential serials in request order and microsecond timestamps in the local monotonic clock domain. The test only reports age if all events arrive, serials are unique and contiguous and timestamps fit between their corresponding sample and the end of the run.

| Images | Requests after warmup | Requests/s | Acquire retries | Age to X completion p50 / p95, ms |
| ---: | ---: | ---: | ---: | ---: |
| 3 | 200 | 177 | 41 | 15.11 / 17.50 |
| 4 | 200 | 239 | 3 | 14.74 / 17.61 |
| 4 | 200 | 230 | 6 | 14.63 / 18.38 |
| 6 | 135 | 312 | 3 | 14.52 / 25.59 |
| 8 | 200 | 390 | 0 | 14.65 / 25.35 |

All completions were copies. Several occurred within one MSC interval, well before any guaranteed panel scanout. Four images preserved similar median copy age and avoided most acquisition retries. Six and eight increased the 95th percentile by about eight milliseconds. The fast path now requests four images for both mailbox and immediate when allowed. The extra 1080p immediate image costs 8.29 MB before alignment. A separate FIFO swapchain without a compatible fast mode still requests three. Native Wayland remains the first choice on a Wayland session.

## 13. How much does direct display save in the full flight renderer?

The following snapshot used the shared renderer and shaders at approximately 12:29 UTC on 2026-12-26. Other renderer work continued during this investigation. These results belong to a moving Wyvern scene with flight geometry, shadow, sky, terrain, water and temporal optics. For each resolution, `host-flight` ran copy–direct–direct–copy, with app thread affinity to CPU 14 and private NVIDIA Weston on 14–15. The default fast mode was mailbox with four images. The 2880 × 1800 test models the internal panel's pixel count on the same NVIDIA renderer and compositor. It does not measure the internal panel's hybrid route.

| Pixels | Requests + warmup per block | Copy GPU p50 | Direct GPU p50 | Direct GPU p95 | Direct GPU p99 | Direct requests/s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1920 × 1080 | 200 + 45 | 1.666–1.694 | 1.613–1.629 | 1.903–2.754 | 2.737–2.942 | 431–481 |
| 2560 × 1440 | 145 + 34 | 2.553–2.575 | 2.465–2.474 | 4.364–4.600 | 4.679–4.757 | 291–330 |
| 2880 × 1800 | 95 + 26 | 3.194–3.245 | 3.076–3.156 | 3.630–4.590 | 4.835–5.347 | 262–271 |

All times are milliseconds. Ranges give the smaller and larger block statistic. The final copy alone cost .040, .079 and .115–.117 ms respectively at the median. The direct transition was about .001 ms or below timer resolution. The corresponding logical read plus write savings are 16.59, 29.49 and 41.47 MB per request.

| Pixels | CPU acquire p50 | Record p50 | Submit p50 | Present p50 | CPU wall p50 | Wall p95 | Wall p99 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1920 × 1080 | .023–.028 | .109–.161 | .008–.011 | 1.780–1.819 | 1.956–2.057 | 2.635–3.892 | 4.225–4.350 |
| 2560 × 1440 | .026–.030 | .123–.149 | .009–.011 | 2.642–2.721 | 2.796–2.933 | 5.117–5.484 | 5.774–5.869 |
| 2880 × 1800 | .028 | .137–.160 | .010–.011 | 3.275–3.299 | 3.476–3.609 | 4.842–5.885 | 6.073–6.793 |

The CPU spends much of this interval inside the presentation call, overlapping GPU work. Adding those two intervals would double-count time. Two 1080p direct blocks of 270 requests with 42 warmup and no GPU timestamps produced 432 and 456 requests/s. The copy and direct wall-time distributions overlap. The removed GPU work is measurable, while the evidence is insufficient to promise a fixed percentage increase in whole-game throughput.

## 14. Which devices can actually run the flight passes?

The [Vulkan limits](https://docs.vulkan.org/spec/latest/chapters/limits.html) and [mandatory format tables](https://docs.vulkan.org/spec/latest/chapters/formats.html) leave room for devices that expose Vulkan 1.3 and can present but lack an essential renderer feature. The windowed device check covers the current land pass's 21 combined samplers, five simultaneous storage images for mip generation, 128-wide terrain scans, 256-invocation wave workgroups, sampled D32 depth attachments, sampled R32 float shadow storage and linearly sampled uploads of R16 UNORM heights, RGBA32 float atmospheric data and RGBA16 SNORM rotor data.

These requirements are checked before preferring discrete hardware. Standalone headless GPU creation skips scene requirements. At pipeline creation each pass checks its actual per-stage and descriptor-set limits plus push constant size. A combined image sampler counts against both sampled-image and sampler capacity. The descriptor pool reserves both frame slots while a single pipeline layout uses one slot's bindings. These checks are outside the render loop.

The headless test lowered eleven independent pass limits and verified the expected diagnostic in each case. The optional window test linked wrappers that reduced only the capabilities returned to the executable. Nine unsupported configurations were rejected before device creation. The same artificially reduced sampler capacity did not prevent opening a headless GPU. Reducing the sampler capacity of only the RTX switched the windowed renderer to the 780M. The Vulkan driver and desktop configuration were unchanged.

## 15. Live-loop integration

The SDL video thread owns window and Vulkan surface operations. Drain the SDL event queue before acquisition, passing each event through `Host::handle`. A successful acquisition returns a fence-complete frame slot with its previous timing report. Its direct target is borrowed until presentation. On a resize, the caller can drain old graphics work, replace the renderer using `host.extent`, and keep the already acquired image. Minimized windows can [wait for events without removing the next event](https://wiki.libsdl.org/SDL2/SDL_WaitEventTimeout). After ordinary bounded acquisition timeouts, pump events and retry. A normal frame has one begin, record and present.

```cpp
Host host;
host.open(title, width, height, fullscreen, vsync, timing);
std::unique_ptr<Renderer> renderer;
HostDrain guard{host};
while (running) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        host.handle(e);
        // Handle quit, focus, hotplug and commands.
    }
    if (!running) break;
    auto *frame = host.acquire(!capture);
    if (!frame) {
        if (host.minimized()) SDL_WaitEventTimeout(nullptr, 25);
        continue;
    }
    if (!renderer || renderer->final.extent.width != host.extent.width ||
        renderer->final.extent.height != host.extent.height) {
        host.drain();
        renderer.reset();
        renderer = std::make_unique<Renderer>();
        renderer->create(host.gpu, field, host.extent);
    }
    // Sample fresh controls and update the simulation.
    auto cmd = frame->begin();
    renderer->record(cmd, frame->index, field, scene, frame);
    // Record optional overlays and an offscreen capture here.
    host.present(renderer->final);
}
```

Declare the drain guard after all owners of submitted resources. It runs before those owners are destroyed, including during exceptions. The sample preserves the two-frame ring even when GPU timing is disabled. A capture should use `host.acquire(false)` for that frame, ensuring `renderer.final` contains current pixels. With native direct display the offscreen output can hold older data.

Sample controls after blocking waits and before recording. [Pump events](https://wiki.libsdl.org/SDL2/SDL_PumpEvents) on the video thread if fresh state is needed after a long wait. [Relative mouse state](https://wiki.libsdl.org/SDL2/SDL_GetRelativeMouseState) accumulates deltas since the previous read, so adding matching motion events again would double the motion. Discard stale deltas across focus transitions and release mouse capture while unfocused. Treat controller [addition as a device index and removal or remapping as an instance ID](https://wiki.libsdl.org/SDL2/SDL_ControllerDeviceEvent). Clear stale axes and button edges on disconnection. The flight loop decides how to pause simulation while the display is hidden.

## 16. Reproduction

From the repository root, the default host test needs only the engine toolchain and a Vulkan device. On Ubuntu 24.04 with the runtime libraries installed, `tools/deps sdl vulkan glsl validation` can supply missing development files and tools in the project cache. The test binary uses GNU linker wrappers. They do not enter the game.

```sh
make -s -j2 BUILD=build-host build-host/host
tools/validate build-host/host
make -s -j2 BUILD=build-host -f Makefile -f research/host/flight.mk \
    build-host/host-flight build-host/host-limits
```

The optional presentation-clock probe additionally uses libwayland-client development files, wayland-scanner and the stable presentation-time XML from wayland-protocols.

```sh
make -s -j2 BUILD=build-host -f Makefile -f research/host/flight.mk build-host/host-feedback
```

The `isolated` script starts a private output, unsets the real session display handles, and uses dummy audio. Its Wayland path expects Weston 13 with headless EGL. The desktop shell allows real resize tests. The default kiosk shell fills the virtual output, making pixel counts stable. Its X11 path expects xvfb-run, Xauth, xprop and Openbox. These commands exercise optional window behavior independently of the ordinary headless check.

```sh
WSI_SHELL=desktop research/host/isolated wayland tools/validate build-host/host --window
WSI_WIDTH=928 WSI_HEIGHT=580 research/host/isolated x11 tools/validate build-host/host --window
research/host/isolated wayland tools/validate build-host/host-limits
research/host/isolated wayland tools/validate build-host/host-flight 10 4 01
```

The optional X server probe adds libXpresent development files. The nested trial needs Xwayland, Xauth, mcookie, xdpyinfo, xprop and Openbox. It starts only inside the private Weston output. Xvfb does not provide an equivalent accelerated path on this machine.

```sh
make -s -j2 BUILD=build-host -f Makefile -f research/host/flight.mk build-host/host-xfeedback
WSI_SHELL=desktop research/host/isolated wayland research/host/xwayland \
    build-host/host-xfeedback 200 24 1
```

For timings, disable validation and use an available CPU with stable affinity. The first pair compares automatic switching with forced recreation. The second runs the display-only compute test with measurement blocks in copy–direct–direct–copy order. The flight and feedback tests share the same frame-count, warmup, route sequence, v-sync and timestamp arguments.

```sh
research/host/isolated wayland build-host/host --switch 25 0
research/host/isolated wayland build-host/host --switch 25 1
WSI_WIDTH=2560 WSI_HEIGHT=1440 research/host/isolated wayland \
    build-host/host --bench 600 120 0 1 100 0110
WSI_WIDTH=1920 WSI_HEIGHT=1080 research/host/isolated wayland \
    build-host/host-flight 200 45 0110 0 1
WSI_WIDTH=1920 WSI_HEIGHT=1080 research/host/isolated wayland \
    build-host/host-feedback 470 45 1 0 1
WSI_WIDTH=1920 WSI_HEIGHT=1080 research/host/isolated wayland \
    build-host/host-feedback 55 8 1 1 1
```

`WSI_SCALE=2` tests high-DPI behavior. `WSI_REPAINT_WINDOW=16` changes the private Weston's repaint window. `WSI_EGL_VENDOR=/usr/share/glvnd/egl_vendor.d/50_mesa.json` selects Mesa surfaceless EGL for the compositor process alone on this machine. Check the reported GL renderer. `FLY_GPU=AMD` selects a game renderer by name. `WSI_TIMEOUT` sets the test command timeout in seconds. The selected display compositor, affinity, driver, shader-cache warmth, concurrent workloads, power limits, GPU clocks and current content all affect results. The historical worker, alternate FIFO depth, requested image counts and forced BGRA Wayland comparisons were private experimental builds. The maintained test programs reproduce the shipping paths and the forced recreation control.
