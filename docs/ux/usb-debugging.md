# USB Debugging — SSH over USB-C

**Status:** Implemented. Settings → connections → remote login over usb
(named "usb debugging" until 2026-12-24; the code and the helper keep that name).

## 1. What it does

USB debugging exposes the Brick Pro as a USB Ethernet device named
**PocketOS USB Debugging** and runs SSH over the cable. It does not need
Wi-Fi, a router, or a shared network:

| Side | Address |
| :--- | :--- |
| Handheld (`usb0`) | `192.168.7.2/24` |
| Computer | `192.168.7.1/24` (DHCP, no router option so the computer keeps its normal internet route) |
| SSH | `192.168.7.2:22`, password shown on the page, different on every handheld (or `.pocketos/authorized_keys` on the card) |

Connect from a terminal with:

```
ssh root@192.168.7.2
```

macOS creates the host interface automatically (Apple USB CDC ECM). Linux
uses `cdc_ether` / `usbnet` and DHCP or the static host address above.

## 2. Settings and states

Settings → connections → remote login over usb opens the controller-first panel:

| State | Meaning |
| :--- | :--- |
| `off` | USB debugging is off; the gadget and USB network are removed. |
| `waiting for a computer` | Enabled, waiting for a host to configure the gadget and bring the USB link up (also shown before a cable is connected). |
| `connected` | The USB Ethernet link is up; the SSH listener is starting or not ready yet. |
| `ready` | The listener is ready; the panel shows the device/computer addresses, command and password. |
| `error` | Setup or SSH failed. The backend message and hint are shown; turning it off and on retries. |

Panel rows:

- **remote login over usb** — toggle with `A` (or `Left` / `Right`). Shows the current
  state; while a lifecycle helper runs it reads `starting…` / `stopping…`.
- **diagnostics** — opens the diagnostics view. `A` runs the checks again,
  `X` switches between **checks** (pass/fail list) and **details** (advanced
  developer information: mode, interface, controller state, cable, kernel
  support, gadget, DHCP, SSH listener, last event, status/log paths).
  `B` returns to the main panel.

`B` closes the panel and returns focus to the settings row. A global USB
trident appears in the top bar whenever USB debugging is enabled: muted while
waiting, text while connected, text with an accent dot when SSH is ready, and
danger while in error. State changes also raise a global toast (popup).

## 3. Backend architecture

- **Daemon:** `daemons/pocket-usbnet` (Rust, `pocket-usbnet`).
  `daemon` manages the gadget/network/SSH; `cleanup` tears it down;
  `status` prints the status file; `diagnostics` emits the pipe-delimited
  `info|key|value|` and `check|name|pass|fail|detail` lines consumed by the UI.
- **Kernel gadget:** the vendor 4.9.191 kernel has configfs gadget support but
  no ECM/RNDIS net functions built in (`CONFIG_USB_CONFIGFS_ECM` is unset).
  `pocket-usbnet` loads the A133-built `u_ether.ko` and `usb_f_ecm.ko` from
  `/lib/modules/4.9.191/extra/`, creates the `pocketos_usb` CDC ECM gadget in
  configfs (`1d6b:0104`, product `PocketOS USB Debugging`, fixed MACs), and
  binds the single UDC `5100000.udc-controller`. The kernel creates `usb0`.
- **Why Allwinner-source modules:** Allwinner's `include/linux/usb/composite.h`
  adds a field to `struct usb_function_instance`; modules built against
  vanilla kernel.org 4.9.191 corrupt slab memory when loaded. The build script
  `scripts/build-usb-gadget-modules.sh` downloads/verifies the Zero-Labs-CFW
  `linux-4.9.191-a133` source tarball, applies the stored vendor config
  (`os/package/pocket-usbnet/a133-4.9.191.config`), runs `modules_prepare`, and
  builds the two modules against the target toolchain.
- **Cable handling:** the vendor UDC never reports an unplug by itself. The
  daemon watches `/sys/class/power_supply/axp2202-usb/online` and drives the
  UDC `soft_connect` `disconnect` / `connect` edges, binding with the pullup
  released when started without a cable.
- **Network:** `usb0` gets `192.168.7.2/24` and is brought up. A small UDP
  DHCP server bound to port 67 on `usb0` gives the host `192.168.7.1/24` with
  no router option. A route conflict on `192.168.7.0/24` is reported as an
  `ip_config` error instead of hijacking another network.
- **Charging speed (2026-12-24, `src/charge.rs`):** once a host configures the
  gadget, the vendor driver allows 500 mA (`pmu_usbpc_cur`; a charger gets 2500 mA),
  which charged at about a third of the usual speed. The daemon raises exactly that
  value to 1500 mA (`0x17`) and the input voltage floor from 3.96 to 4.36 V (`0x16`),
  so a weak port makes the chip draw less; the floor goes back when the cable does.
  A wall charger never configures the gadget and is left alone.
- **Rest (2026-12-24, `src/wait.rs`):** the loop sleeps until a kernel power or USB
  event, a stop signal or a timeout: 3 s without a cable (one sysfs read, a full look
  once a minute), 2 s when connected, 500 ms for 10 s after a change.
- **SSH:** when the Wi-Fi SSH setting is on, its wildcard Dropbear is reused
  (listening on `0.0.0.0:22`); when Wi-Fi SSH is off, `pocket-usbnet` starts
  its own Dropbear bound strictly to `192.168.7.2:22` and tracks it in
  `/run/pocketos/dropbear-usb.pid`. `S50dropbear` stops only that USB-only
  listener before starting the wildcard one, so toggling Wi-Fi SSH never
  breaks the other service.
- **Lifecycle helper:** `/usr/libexec/pocketos/pocket-usbdebug`
  `on|off|stop|status|diagnostics|cleanup`. `on` sets the persistent flag
  `<card>/.pocketos/usb-debug-enabled` and starts the daemon under a lock;
  `off` removes the flag and stops/cleans up; `stop` stops/cleans up **without**
  touching the flag, so reboot/shutdown keeps the saved choice. The helper uses
  BusyBox `flock` when available (fallback directory lock) and closes the lock
  fd before spawning the daemon.
- **Status:** `/run/pocketos/usb-debug.status` is replaced atomically
  whenever something in it changes (and removed when off); `heartbeat` is the time
  of that write. Fields include `state`,
  `enabled`, `mode=ecm`, `interface`, `ip`, `host_ip`, `udc`, `udc_state`,
  `cable_online`, `host_detected`, `usb_link`, `iface_up`, `ip_ok`, `dhcp_ok`,
  `ssh_ready`, `ssh_listening`, `ssh_owned`, `connected_since`,
  `error_class`, `error`, `hint`, `last_event`, `kernel_support`, `heartbeat`.
- **Boot:** `etc/init.d/S51pocket-usbdebug` runs after `S50dropbear`. On
  `start` it restores the saved flag; `stop` calls the helper's `stop` so the
  flag survives shutdown/reboot.

## 4. Error classes

`udc_missing`, `configfs`, `kmod_missing`, `kmod_load`, `gadget`,
`gadget_bind`, `ip_config`, `interface`, `ssh_missing`, `ssh_port`,
`ssh_start`. The panel shows the backend message and hint, and the diagnostics
details page shows the raw fields.

## 5. Build and packaging

- `os/package/pocket-usbnet` builds the Rust daemon (Buildroot cargo package)
  and installs it plus `u_ether.ko` / `usb_f_ecm.ko` to
  `/usr/bin/pocket-usbnet` and `/lib/modules/4.9.191/extra/`.
- `scripts/build-usb-gadget-modules.sh` is called from the package pre-build
  hook and can also be run by hand inside the build container. Outputs are
  cached under `build/kmod/`.
- `BR2_PACKAGE_POCKET_USBNET=y` is in
  `os/configs/common.config`; `scripts/push-dev.sh`
  maps `--build=usbnet` (and auto-detects changes) and restarts the service
  when its binary changes. Push a new `.ko` while the old module is loaded
  requires a reboot to reload the module.
- UI files: `frontend/src/domains/settings/settings_usb{.h,.c,_view.c}`;
  settings row/integration in `settings_data.c`, `settings_screen.c`,
  `settings_view_grid.c`; top bar glyph in `shell_chrome.c`; tick/redraw in
  `shell.c` and `main_wait.c`; `S50dropbear` cooperation.

## 6. Validation checklist

Done on hardware (TrimUI Brick Pro + macOS host):

- CDC ECM gadget enumerates as `PocketOS USB Debugging`; macOS creates the
  USB Ethernet interface and obtains `192.168.7.1` by DHCP from the device.
- `ping 192.168.7.2` and `ssh root@192.168.7.2` work over USB.
- With the Wi-Fi SSH setting off, the USB Dropbear listens only on
  `192.168.7.2:22` (`ssh_owned=1`) and SSH still works over USB.
- Settings panel opens from Settings → connections → remote login over usb with
  controller-only input; states, diagnostics checks/details, and `A` toggle
  off/on were exercised on-device via injected gamepad events and framebuffer
  captures.
- Turning off removes the configfs gadget and `usb0`; turning on recreates
  them and the host gets DHCP again.
- Reboot with the flag set restores USB debugging and SSH automatically;
  the saved flag persists across shutdown/reboot.
- `./scripts/check-architecture.sh` passes.
