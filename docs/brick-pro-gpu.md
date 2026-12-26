# TrimUI Brick Pro GPU (PowerVR GE8300): what ships and how SDL2 can use it

Status: **Live** (2026-12-12). §1–§4 come from a read-only extraction of the MustardOS 2606.0 Andromeda Brick Pro image (`MustardOS_TUI-BRICK-PRO_2606.0_ANDROMEDA-db2a3bd0.img`, p5 rootfs). §5–§6 were **verified on a Brick Pro** (GLES2 on screen, PortMaster GUI and a port launched from the UI). The blobs are packaged by `os/package/brick-pro-vendor/` from `device/brick-pro-vendor/` (provenance and sha256 in `device/brick-pro-vendor/NOTICE`).

## 1. Kernel match

- The muOS image boots the **same `kernel.bin`** as PocketOS (sha256 `2f4a7a3e…8b0984`, `Linux 4.9.191 TRIMUIDEV #535 SMP PREEMPT Wed Oct 9 07:30:02 UTC 2024`). The kernel has no `MODVERSIONS` and no module signing.
- `pvrsrvkm.ko` and `dc_sunxi.ko` have vermagic `4.9.191 SMP preempt mod_unload aarch64`, the same as the kernel. Every undefined symbol in them is exported by the kernel or by `pvrsrvkm` (`DCRegisterDevice`, `DCUnregisterDevice`, `DCDisplayConfigurationRetired`). This was checked against the kernel image's symbol strings.
- DDK versions match: the module is `Rogue_DDK_Linux rogueddk 1.19@6345021`, and `libGLESv2.so` reports `OpenGL ES 3.2 build 1.19@6345021`. Firmware is `rgx.fw.22.102.54.38` / `rgx.sh.22.102.54.38` (BVNC 22.102.54.38).

## 2. What `brick-pro-vendor` installs (GPU option)

| Target path | Notes |
| :--- | :--- |
| `/lib/modules/4.9.191/extra/pvrsrvkm.ko`, `dc_sunxi.ko` | `dc_sunxi` depends on `pvrsrvkm` |
| `/usr/lib/libEGL.so` (SONAME `libEGL.so.1`) | small front end, `NEEDED libIMGegl.so` |
| `/usr/lib/libGLESv2.so` (`libGLESv2.so.2`) | GLES 2/3.2 |
| `/usr/lib/libGLES_CM.so` (`libGLES_CM.so.1`) | GLES 1.1; links `libGLESv1_CM.so{,.1}` |
| `/usr/lib/libIMGegl.so`, `libsrv_um.so`, `libusc.so`, `libglslcompiler.so` | DDK core |
| `/usr/lib/libpvrNULL_WSEGL.so` | window system: draws through the `dc_sunxi` display class, not through `/dev/fb0` writes. |
| `/etc/powervr.ini` (ours, rootfs overlay) | driver settings, one section per **program name**. `ShaderRecompileEnable=0` for `pocketos-ui`: why, and what else was tried: `docs/psp-performance.md` §2.5, §4. |
| `/usr/bin/pvrsrvctl` | not run at boot (muOS does not run it with DDK 1.19); kept for manual tests |
| `/lib/firmware/rgx.fw.22.102.54.38`, `rgx.sh.22.102.54.38` | loaded by the kernel directly from `/lib/firmware` |
| `/etc/init.d/S08pocket-gpu` | loads `pvrsrvkm` then `dc_sunxi`, sets `PVRDebugLevel=0`, writes `/run/pocketos/gpu` (1 or 0), logs to `/var/log/pocketos-gpu.log`. Skipped when the BOOT partition has a file `pocketos-no-gpu`. |
| `/etc/modprobe.d/brick-pro-gpu.conf` | blacklists alias autoload of `pvrsrvkm` (OF alias `img,gpu`) so eudev does not load it before S08 |

All blobs need only `GLIBC_2.17` symbols, and the libs need `libstdc++` (for `libglslcompiler`). Both are in the PocketOS rootfs (glibc 2.38). The userspace takes about 5.5 MiB and the modules about 2 MiB.

Not shipped (not needed for GLES): `libufwriter.so` (36 MiB), `libPVROCL`, `libVK_IMG`, `libPVRScopeServices`. The 44 MiB `libmali.so` in the muOS rootfs is for the H700 (Mali) devices that share that rootfs.

## 3. How muOS brings the GPU up on `tui-brick-pro`

1. eudev loads `pvrsrvkm` through its device alias during boot (comment in muOS `script/device/module.sh`).
2. `script/device/module.sh load`, `tui*` branch: `modprobe -q dc_sunxi`.
3. `script/init/async/S05device.sh`, `tui*` branch: `echo 0 > /sys/module/pvrsrvkm/parameters/PVRDebugLevel`, then `setalpha 0` (a proprietary TrimUI tool that resets display-layer alpha; PocketOS does not ship it, see §6).
4. There is no `pvrsrvctl --start` anywhere in muOS. (Knulli runs it on the same DDK; it should be harmless.)

## 4. Which SDL2 backend muOS uses

muOS ships its own SDL2 builds. `strings` on them shows:

| File | Version | Video drivers | Renderers |
| :--- | :--- | :--- | :--- |
| `libSDL2-2.0.so.0` (the active one) | `SDL-2.30.12-no-vcs` | **`mali`**, `dummy` (no `kmsdrm`, `x11`, `wayland`) | `opengles2`, `opengles`, `software` |
| `libSDL2-2.0.so.0.2800.5` | `SDL-2.28.5-gd4a7d7503`, built from a tree named `SDL-malifbdev-rot` | `mali` | same |

The `mali` driver is the **"mali-fbdev"** backend (`mali-fbdev: Could not open framebuffer device`, `/dev/fb0`, `mali-fbdev: Can't create EGL window surface`). It reads the panel size from `/dev/fb0` and creates an EGL window surface with `libEGL.so` / `libGLESv2.so` (loaded with `dlopen`). muOS's fork also adds its own hints (`SDL_ROTATION`, `SDL_HQ_SCALER`, `SDL_BLITTER_DISABLED`), which PocketOS does not need at rotation 0.

So **the GE8300 is driven by SDL2's `mali` (fbdev EGL) video driver plus the GLES2 renderer.** There is no DRM/KMS device on this kernel.

## 5. How PocketOS drives it (implemented, verified on device)

**No KMS/GBM.** `pvrsrvkm` creates `/dev/dri/card0` and `renderD128`, but that is the PVR services node, not a KMS display, and there is no `libgbm`. SDL's `kmsdrm` cannot work. `BR2_PACKAGE_SDL2_KMSDRM=y` in the defconfig is dropped by Buildroot (no `HAS_LIBGBM`) and is harmless.

**EGL with the NULL window system works directly.** `eglGetDisplay(EGL_DEFAULT_DISPLAY)` plus `eglCreateWindowSurface(dpy, cfg, (EGLNativeWindowType)0, NULL)` gives a 1024×768 surface (`GL_RENDERER` `PowerVR Rogue GE8300`, `OpenGL ES 3.2 build 1.19@6345021`, EGL 1.4), vsynced at 60.1 fps, with no `pvrsrvctl --start`. `dc_sunxi` presents by page-flipping inside fb0 (`/sys/class/disp/disp/attr/sys` shows the layer crop alternating between y=0 and y=768; `FBIOGET_VSCREENINFO` keeps reporting yoffset 0). Reading `/dev/fb0` at the page the crop points to gives a correct screenshot.

**SDL2 driver: `os/patches/sdl2/0001-video-add-fbdev-egl-mali-driver.patch`.** A small PocketOS-written backend (`src/video/fbegl/`, modelled on SDL's own vivante and raspberry drivers; no muOS or Knulli code) registered as **`mali`**, the name ports written for other A133 firmwares expect. It reads the panel size from fb0 (`SDL_FBEGL_SIZE=WxH` overrides), forces one fullscreen OpenGL window (SDL maps any requested size to the panel), uses EGL_DEFAULT_DISPLAY and a NULL native window, and takes input from evdev (SDL's joystick/game controller code is separate and unchanged). The patch edits `configure.ac` and the generated `configure` by hand (`--enable-video-fbegl`, default off), so Buildroot needs no autoreconf.

**Build switches: `os/package/brick-pro-vendor/brick-pro-vendor.mk`** (only with `BR2_PACKAGE_BRICK_PRO_VENDOR_GPU`): `SDL2_CONF_OPTS += --enable-video-dummy --enable-video-fbegl --enable-video-opengles --disable-video-opengles1 --enable-video-opengles2`, and `CPPFLAGS` gets `-idirafter <sdl2>/src/video/khronos` so configure finds SDL's bundled Khronos headers. SDL dlopens `libEGL`/`libGLESv2` at run time, so the vendor package is **not** made a `HAS_LIBEGL`/`HAS_LIBGLES` provider (that would flip mpv, FFmpeg and others to GL builds). Result: `Video drivers: dummy opengl_es2 mali(fbegl)`; the GLES2 SDL_Renderer is the default for ports. GLES1 renderer is off (no `GLES/gl.h`), but ES1 contexts still load `libGLESv1_CM`.

**Existing output trees:** the conf change does not retrigger SDL2 by itself: run `scripts/build-image.sh --dev=sdl2` (dirclean + re-patch) or `push-dev.sh <ip> --build=sdl2`.

**PSP games use the GPU inside `pocketos-ui`** (`frontend/src/domains/games/retroarch_hw.c`, `docs/libretro-cores.md`): an off-screen EGL context (1 × 1 pbuffer + framebuffer object) that never presents. For the sharp and soft looks without a bezel, `retroarch_show.c` exports `/dev/fb0` as a dma-buf, imports it as an `EGLImage` and lets the GPU scale the picture into the hidden page; the pan waits for the fence of that drawing. This costs the UI thread 1 to 2 ms a frame. Otherwise the picture is read back: direct `glReadPixels` is the fast way (5 ms at 480 × 272, on its own thread); through a pixel buffer object it took 31 ms. `POCKETOS_GPU_READBACK=1` (dev) forces the read-back.

**The rest of `pocketos-ui` is unaffected:** it pins `SDL_HINT_VIDEODRIVER=dummy` and `SDL_HINT_RENDER_DRIVER=software` and blits fb0 itself; it pans to its own pages on its first frame, so whatever page a GL client left on screen is replaced. Checked: the UI restarts cleanly after GLES clients, PortMaster and a port.

## 6. Device results (2026-12-12)

| Test | Result |
| :--- | :--- |
| Raw EGL/GLES2 triangle, NULL native window | 60.1 fps, correct image in fb0 |
| SDL2 `SDL_VIDEODRIVER=mali`, accelerated renderer | renderer `opengles2`, window 1024×768 for a 640×480 request, 60 fps |
| `PocketOS-Gamepad` as SDL game controller | recognised (GUID `060064634f50…`, CRC field ignored by our mapping), buttons a/b/x/y/back/start/guide/dpad match `gamecontrollerdb.pocketos.txt` |
| PortMaster GUI (pugwash/PySDL2) | draws, D-pad/A/B work, downloads and installs ports, exits back to the UI |
| UI after a GL client | correct (no layer-alpha or pan fix needed: PocketOS does not need muOS's `setalpha`) |

Still open: `PVRDebugLevel` burst at insmod has not caused trouble so far; `pvrsrvctl` is still not needed.
