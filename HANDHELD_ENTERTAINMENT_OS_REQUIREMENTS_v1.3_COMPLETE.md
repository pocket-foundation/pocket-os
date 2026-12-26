# Handheld Entertainment OS
## Product Requirements & Engineering Specification

**Document status:** Draft for implementation planning  
**Version:** 1.3  
**Last updated:** 2026-12-05  
**Revision:** Version 1.1 power-management and media-control expansion; version 1.2 unified cross-media Recent Activity and History; version 1.3 beginner-friendly emulator configuration, per-console/per-game emulator profiles and selection, progressive disclosure of advanced and native RetroArch settings, and a three-channel in-game audio mixer.  
**Audience:** Product, UX/UI, frontend, backend, systems, Linux, QA, release engineering, and community developers  
**Primary product concept:** A handheld multimedia operating system with a first-class retro-gaming environment and integrated music, video, reading, photo, file-management, and web-companion experiences.

> This document is the functional source of truth for the product scope. Requirements marked **MUST** are release requirements unless explicitly marked hardware-dependent. **SHOULD** means strongly recommended. **MAY** means optional or later-phase functionality. If a capability is unavailable on a particular hardware model, the UI MUST explain why instead of silently failing or displaying a non-functional control.

---

## Revision history

| Version | Date | Summary |
|---|---|---|
| 1.0 | 2026-12-05 | Initial product and engineering specification. |
| 1.1 | 2026-12-05 | Added an implementation-level power-state contract, Display Off/Audio-only mode, sleep/resume lifecycle, global hotkey service, media-key routing, lock/pocket protection, background playback lifecycle, detailed sleep timer behavior, diagnostics, APIs, data entities, testing, release gates, and delivery criteria. |
| 1.2 | 2026-12-05 | Added a unified Recent Activity and History system across games, music, videos, books, comics, audiobooks, and podcasts, including event semantics, per-media details, Home and dashboard views, filters, resume behavior, retention, privacy, APIs, persistence, backup, and QA acceptance tests. |
| 1.3 | 2026-12-05 | Added beginner-first emulator settings, console-level and per-game emulator selection and configuration, explicit save scopes and inheritance, hidden-by-default advanced/native RetroArch settings controlled globally, and a three-channel in-game mixer for master, music, and game volume with defined game-exit behavior. |

---

# 1. Product Summary

The product is a Linux-based handheld entertainment OS. It combines a console-like system shell, retro game frontend, emulator management, full-featured media applications, a universal file manager, shared media services, and a browser-based companion dashboard.

The product must feel like one coherent operating system, not a collection of unrelated applications.

## 1.1 Product promise

- One device for games, music, movies, books, comics, and photos.
- One searchable library across all supported content types.
- One consistent controller-first interface.
- One shared playback and media-session system.
- One unified Recent Activity history across games, music, videos, books, and comics.
- Seamless movement between applications without losing playback, game, or reading context.
- Full local operation without requiring an internet connection.
- A web dashboard for uploading, browsing, organizing, and remotely controlling the device.
- Community customization through themes, metadata providers, and extensions.

## 1.2 Product principles

1. **Controller-first:** Every essential operation MUST be possible without a touchscreen, mouse, or keyboard.
2. **Offline-first:** Core features MUST remain useful without internet access. Internet is only required for optional online services, provider lookups, updates, and synchronization targets.
3. **Context preservation:** Switching applications MUST NOT unintentionally stop media, terminate a game, reset a reader, or discard a queue.
4. **Fast and predictable:** Navigation, search, opening local content, and opening the system overlay must feel immediate.
5. **One source of truth:** Shared data such as playlists, bookmarks, playback sessions, Recent Activity, favorites, metadata, and settings MUST be owned by shared services rather than separately duplicated by each UI.
6. **Hardware-aware:** Hardware-specific controls MUST be discovered and exposed only when supported.
7. **Safe by default:** Destructive file actions, system administration, remote access, and update operations require appropriate safeguards.
8. **Customizable without becoming fragile:** Themes and extensions MUST NOT be able to compromise core system services or unrestricted filesystem access.
9. **Power-state clarity:** Display-off, audio-only operation, suspend, and shutdown MUST be distinct states with explicit entry, exit, wake, and media behavior.
10. **Media controls are system-wide:** Active media MUST be controllable without opening its application, including while another application is foregrounded and while the display is off.
11. **Background work is intentional:** Long-running playback and transfers MUST be managed by services with explicit resource, battery, recovery, and user-control policies.
12. **Progressive disclosure:** Everyday emulator settings MUST be understandable to non-technical users. Advanced controls MUST be hidden until explicitly enabled in global settings, and raw RetroArch configuration MUST be separately opt-in.
13. **Configuration inheritance is predictable:** Emulator selection and settings MUST support global defaults, per-console profiles, and per-game overrides with visible scope and non-destructive reset behavior.

## 1.3 Target devices

The OS targets Linux-based handheld devices, including devices with:

- One or two displays.
- 4:3, 16:9, or other display aspect ratios.
- Physical D-pad, face buttons, shoulder buttons, triggers, analog sticks, and system buttons.
- Optional touchscreen, including dual-screen devices where only one display is touch-enabled.
- Internal storage, removable SD cards, and USB storage.
- Wi-Fi and optional Bluetooth.
- Optional speakers, headphone output, vibration motor, LEDs, fan, gyroscope, accelerometer, and lid sensor.

Hardware-dependent capabilities MUST be represented through a capability registry. A device without a fan, ambient-light sensor, Bluetooth, second screen, or hardware video decoder MUST NOT display controls that imply those capabilities exist.

## 1.4 Out of scope for the first release

Unless separately approved, the first release does not need to provide:

- A general-purpose desktop environment equivalent to a PC distribution.
- A full photo-editing suite equivalent to professional desktop software.
- A cloud-hosted media service or public account system.
- Public social networking, user messaging, or public user-generated-content hosting.
- Automatic downloading or distribution of copyrighted ROMs, BIOS files, movies, music, books, or comics.
- A proprietary emulator implementation for every platform.
- DRM circumvention.

---

# 2. Requirement Language, Priority, and Acceptance

## 2.1 Requirement keywords

- **MUST:** Required for the stated release scope.
- **SHOULD:** Expected unless a documented technical reason prevents it.
- **MAY:** Optional or future enhancement.
- **HARDWARE-DEPENDENT:** Required only when the hardware and drivers expose the capability.
- **PROVIDER-DEPENDENT:** Depends on third-party API availability, terms, quotas, and licensing.

## 2.2 Priority levels

| Priority | Meaning |
|---|---|
| P0 | Core OS usability and initial release blocker |
| P1 | High-value capability expected in the first complete product release |
| P2 | Important enhancement after core stability |
| P3 | Advanced ecosystem or community feature |

Priority does not override safety or hardware constraints.

## 2.3 Acceptance criteria

Every feature MUST have:

- A defined entry point and navigation path.
- Defined supported inputs: controller, touchscreen, keyboard/mouse, and web where applicable.
- Defined loading, empty, success, error, and unavailable states.
- Defined persistence behavior across app switch, sleep, reboot, and removable-media disconnection.
- Defined access control and data ownership where relevant.
- Automated tests for business logic and regression tests for critical flows.
- Manual acceptance tests on every supported hardware class.

No UI control may be displayed as functional unless its action is implemented and its result is observable.

---

# 3. System Architecture

## 3.1 High-level layers

The product MUST be divided into the following layers:

1. **Hardware and Linux layer:** Kernel, drivers, display, input, audio, storage, networking, power, thermal management, and device firmware interfaces.
2. **System services:** Hardware abstraction, power manager, audio service, network manager, storage manager, notification service, update manager, and diagnostics.
3. **Shared application services:** Media library, metadata, artwork, search, playback sessions, playlists, bookmarks, transfer manager, and sync engine.
4. **Applications:** Gaming Center, Music, Video, Books/Comics, Photos, File Explorer, and Settings.
5. **OS shell:** Home, navigation, app switching, quick settings, global search entry point, notifications, lock screen, global hotkey routing, and in-game overlay.
6. **Web companion:** Browser UI using the same shared services and authorized OS APIs.

## 3.2 Architectural rules

- Applications MUST use documented service APIs instead of independently managing shared state.
- The OS shell MUST own global navigation and system overlays.
- The Playback Session Manager MUST own playback target and session state.
- The Audio Service MUST own system output routing, mixing policy, per-output and per-application volume, and audio focus.
- The Hotkey Manager MUST own global physical-input shortcut recognition and dispatch independently of foreground application UI.
- The Power Service MUST own the power-state machine, sleep/wake policy, wake-source policy, and coordination with audio, display, input, and background services.
- The Background Scheduler MUST apply resource and battery policy to long-running services without treating an application window as the owner of its background work.
- Lock-screen and pocket-protection behavior MUST be enforced by the OS shell/input layer, not independently by each application.
- The Library Service MUST own indexed media records and source locations.
- The File Service MUST own filesystem operations and storage permissions.
- The Web Dashboard MUST NOT directly modify internal databases or system files outside authorized APIs.
- Emulator launch and game-session lifecycle MUST be managed by the Gaming/Emulator service.
- Shared services MUST expose versioned APIs and explicit error responses.
- Service restart MUST not silently corrupt user data or lose persistent metadata.

## 3.3 Suggested service boundaries

| Service | Responsibilities |
|---|---|
| Device Capability Service | Enumerate displays, inputs, storage, audio, sensors, power features |
| OS Settings Service | Persist and apply system settings |
| Navigation/Session Service | Application stack, active context, restore destination |
| Power Service | Power-state machine, sleep/wake, lid, power button, wake sources, battery policy, transition coordination |
| Display Service | Brightness, rotation, display mode, panel power, display timeout, screen routing |
| Audio Service | Output devices, master/per-app volume, separate game/music stream gains, routing, mixing, audio focus, media-key integration |
| Hotkey Manager | Global chord recognition, press/hold/double-press timing, profiles, priority, conflict resolution, dispatch |
| Lock Screen/Input Guard | Lock state, pocket protection, input filtering, permitted lock-screen controls |
| Background Scheduler | Background service lifecycle, resource budgets, battery-aware scheduling, suspend preparation/resume |
| Network Service | Wi-Fi, Bluetooth, IP, network interfaces, connection status |
| Storage Service | Cards, USB, mount/unmount, available space, filesystem status |
| File Service | Browse and perform authorized filesystem operations |
| Transfer Service | Upload, download, copy, move, progress, retry, verification |
| Library Service | Media indexing, media records, collections, favorites |
| Metadata Service | Tags, provider IDs, matching, user overrides |
| Artwork Service | Covers, thumbnails, cache, user-selected assets |
| Search Service | Shared local search index across content types |
| Activity History Service | Canonical cross-media activity events, per-item recent summaries, chronology, retention, removal, and privacy-aware history queries |
| Playback Session Manager | Active sessions, target, position, queue, transport commands |
| Playlist Service | Playlist CRUD, membership, ordering, synchronization |
| Bookmark/Progress Service | Video positions, book positions, game progress references |
| Emulator Service | Emulator registry, installation, compatibility, selection, launch and exit |
| Emulator Configuration Service | Capability-described settings, beginner presets, advanced options, profile inheritance, per-console/per-game overrides, migration and reset |
| BIOS Service | BIOS inventory, hashes, required-file rules, health reports |
| Achievement Service | RetroAchievements integration and notifications |
| Theme Service | Theme loading, validation, installation, updates |
| Web Dashboard Service | HTTP(S), authentication, API, WebSocket, upload endpoints |
| Update/Recovery Service | OS/app updates, verification, rollback and recovery |
| Diagnostics Service | Logs, metrics, health checks, support bundles |

## 3.4 Source of truth

- Persistent application data MUST be stored in a documented, versioned data model.
- Runtime playback state MUST be held by the Playback Session Manager and persisted at safe checkpoints.
- UI components MUST subscribe to service state; they must not treat their local copy as authoritative.
- The device MUST distinguish the currently playing media item from the last played item.
- The Activity History Service MUST be the single source of truth for cross-media recent activity. Applications MUST NOT maintain independent, conflicting Recent Activity histories.
- The Activity History Service MUST distinguish an activity event, an aggregated per-item recent summary, current playback state, and resumable progress. These are related but separate concepts.
- A disconnected SD card or network share MUST mark its content as unavailable, not delete its library records, activity history, or progress.
- User edits MUST be distinguishable from automatically scraped metadata.

---

# 4. OS Shell and Navigation

## 4.1 Main destinations

The primary OS destinations MUST include:

1. Home
2. Games
3. Music
4. Videos
5. Books and Comics
6. Photos
7. Files
8. Applications
9. Global Search
10. Settings

The exact tile/rail layout MAY vary by theme, screen count, and device form factor. The destinations and their semantics MUST remain consistent.

## 4.2 Home screen

The Home screen MUST support configurable sections:

- Continue Playing.
- Continue Watching.
- Continue Listening.
- Continue Reading.
- Recent Activity (one chronological cross-media view of recently launched, played, watched, or read items).
- Recently Played Games.
- Recently Played Music.
- Recently Watched Videos.
- Recently Read Books and Comics.
- Recently Added.
- Favorites.
- Pinned Collections.
- Active Playback.
- Downloads and Transfers.
- Recommended from the local library.

Empty states MUST explain what belongs in the section and provide a direct action to browse or import content.

### 4.2.1 Active media summary — P0

- Home MUST expose the current active media session, including its media type, title, playback state, target, and a direct action to resume or open the relevant player.
- When music is playing with the display off, the session MUST remain active even though no player UI is visible.
- The Home screen MUST distinguish an active session from the last played item.
- A sleep timer or scheduled stop MUST be visible from the active media surface while the display is on.
- Home MUST provide a Recent Activity entry point that opens the unified history view.
- Home MUST be able to display a configurable Recent Activity section with games, music tracks or albums, videos, books, comics/manga, audiobooks, and podcasts in chronological order.
- Users MUST be able to filter the Home Recent Activity view by media type or open a type-specific recent list.
- Recent Activity MUST NOT be a substitute for Continue Playing, Continue Watching, Continue Listening, or Continue Reading; those sections represent resumable/current state and MUST remain distinct.

## 4.3 Application switching and context restoration

- Switching between applications MUST preserve each app's navigation stack where possible.
- Returning to an application MUST restore the previous page, selected item, scroll position, and relevant reader/player state.
- A game session MUST remain alive when opening the OS overlay, music player, or supported companion applications.
- Background media playback MUST continue according to audio focus and power policy.
- Exiting an application MUST be distinct from switching away from it.
- A single application MUST NOT accidentally start duplicate instances when the user returns to it.
- If a context cannot be restored, the system MUST show a clear reason and a safe fallback.

## 4.4 Global overlay and Control Center

The overlay MUST be callable from a hardware shortcut and must not require leaving the active game or media application.

Quick controls:

- Wi-Fi toggle and connected network.
- Bluetooth toggle and connected-device shortcut.
- Master volume and mute.
- Brightness; separate top/bottom values on dual-screen hardware where supported.
- Battery percentage and charging status.
- Performance profile.
- Airplane mode.
- Do Not Disturb.
- Screenshot.
- Screen recording where supported.
- Sleep, restart, and shutdown actions.
- Current media controls.
- Dashboard status and quick access.
- Incognito/privacy mode.

The overlay MUST show whether a displayed volume control affects the handheld output or a browser playback output.

The overlay MUST also expose, when relevant:

- Display-off/audio-only action, distinct from Suspend.
- Current lock/pocket state and an unlock action.
- Active sleep timer and remaining time.
- Active hotkey profile and shortcut help.
- Current power state and the selected lid-close/power-button policy.

## 4.5 Navigation input model

- Every screen MUST expose controller focus and visible focus indication.
- Focus order MUST be deterministic.
- Back MUST return to the prior navigation context, not a hardcoded home page.
- Long-press actions MUST be discoverable and must not be the only way to reach essential functions.
- Touch interactions MUST not break controller focus state.
- The on-screen keyboard MUST support letters, numbers, symbols, password masking, deletion, caret movement, clear, and submit.
- Keyboard focus MUST return to the originating field after the keyboard closes.
- Global shortcuts MUST be processed by the OS input service even when another application is foregrounded, subject to the documented input-ownership and security rules.
- The OS MUST expose a visible, controller-accessible shortcut reference for the active hardware profile.

## 4.6 Lock screen and pocket protection — P1

The OS MUST provide an OS-level lock state for preventing accidental input while keeping eligible background media active.

### Lock screen

- The user MUST be able to lock the device through Control Center, a configurable shortcut, and an optional automatic policy.
- The lock screen MUST support a privacy-conscious Now Playing presentation with configurable album artwork, title, artist, progress, transport controls, battery, and clock.
- The user MUST be able to hide artwork, title, artist, and other sensitive metadata independently.
- The lock screen MUST NOT expose the full library, file browser, settings, dashboard credentials, or destructive operations.
- Unlock MUST require a deliberate user action, such as the configured button combination or PIN where configured.
- Locking the UI MUST NOT stop music, audiobook, podcast, or an explicitly permitted background transfer.
- Lock state MUST be preserved through display-off and supported suspend/resume transitions.

### Pocket protection

- Pocket protection MUST prevent accidental navigation, game inputs, touchscreen gestures, and unintended application launches while locked/display-off.
- Approved media controls and wake controls MAY remain available according to the active profile.
- Pocket protection MUST distinguish an intentional media shortcut from incidental button presses.
- The system MUST support configurable activation: manual, automatic on display-off, or automatic after a configured delay.
- Touchscreen input MUST be ignored while pocket protection is active unless an explicit unlock gesture is supported and configured.
- The UI MUST provide clear feedback when a command is rejected because the device is locked.
- Lock/pocket behavior MUST be hardware-aware and MUST NOT assume a proximity sensor exists.

---

# 5. System Settings

## 5.1 Network and connectivity — P0

- Enable/disable Wi-Fi.
- Scan available networks.
- Connect to secured/open networks.
- Manage saved networks and forget networks.
- Support hidden SSIDs.
- Show connection state, signal strength, IP address, gateway, DNS, and MAC address where available.
- DHCP and static IPv4 configuration.
- IPv6 status/configuration where supported.
- Custom DNS.
- Ethernet status/configuration where supported.
- Bluetooth enable/disable, scan, pair, connect, disconnect, and forget.
- Airplane mode.
- Network diagnostics: connectivity test, DNS resolution, and route/ping diagnostics.
- Proxy configuration where supported.
- VPN integration MAY be provided.

## 5.2 Display — P0

- Manual brightness.
- Independent brightness for each display where hardware permits.
- Same-brightness toggle for dual displays.
- Resolution and refresh-rate choices limited to valid modes.
- Orientation and rotation lock where supported.
- UI scaling and font size.
- Color temperature/night mode where supported.
- Color correction and accessibility filters.
- Display timeout.
- Touchscreen enable/disable and calibration where supported.
- Dual-screen layout, mirroring, primary/secondary assignment, and supported app layout options.
- Screenshot format and destination.
- Display-off action separate from suspend; all physical panels MUST be powered down where the driver supports it.
- Independent per-panel display-off control where supported, including dual-screen devices.
- Configurable display timeout and optional timeout override while video is playing or a user-selected reading/game session is active.
- Screen wake behavior and wake-animation policy.
- Prevent unintended display wake from noisy or unsupported input sources.
- Display-off MUST preserve the OS shell and background services required by the selected audio-only policy.

## 5.3 Audio — P0

- Master volume and mute.
- Output device selection.
- Input/microphone selection where available.
- Left/right balance.
- System UI sounds toggle.
- Startup sound toggle.
- Volume limit warning/option.
- Per-output device profile.
- Audio test.
- Audio sample rate/buffer details in Advanced Settings where supported.
- Audio effects and equalizer configuration.
- Per-output profiles for built-in speakers, wired headphones, Bluetooth devices, USB audio, and other detected outputs.
- Independent output volume and mute state for each route.
- Optional per-application volume controls for game audio, music, video, system UI, and browser playback where the audio stack supports separate streams.
- The in-game mixer MUST expose separate Master Volume, Music Volume, and Game Volume controls with the exact scope and reset semantics defined in section 6.7.1.
- Game and music streams MUST be separately tagged/routed for supported emulator integrations; the Audio Service MUST apply stream gains before the shared master/output gain.
- A Music Volume override created while gaming MUST be scoped to that game session and automatically reset to Follow Master on every game-session teardown path.
- Audio focus policies: Mix, Duck, Replace, Pause, and application-defined behavior, with explicit fallback when a target cannot mix.
- Audio focus MUST be centrally arbitrated by the Audio Service; applications MUST NOT independently seize or restore focus in conflicting ways.
- Bluetooth media-button support for play/pause, previous, next, and volume where the device/protocol exposes those events.
- Wired headset media-button support where hardware exposes those events.
- Automatic output route selection and configurable behavior when headphones connect or disconnect.
- Optional volume fade during route changes to reduce sudden loud output.
- Output-specific equalizer, preamp, limiter, balance, and loudness settings.
- Audio diagnostic view showing active output, route, sample rate, channel layout, active streams, and relevant errors where available.
- A master volume action MUST have a clearly defined target; browser playback volume MUST remain independent from handheld master volume.

## 5.4 Power and battery — P0

- Battery percentage and charging/discharging/full state.
- Charging power and battery health only where exposed by hardware.
- Battery temperature only where safely exposed.
- Battery saver.
- Quiet/Balanced/Performance profiles.
- Sleep and display timeout.
- Lid-close action: sleep, shutdown, do nothing, or close media according to supported hardware and privacy policy.
- Power button action.
- Critical battery notification/action.
- Auto shutdown where configured.
- Charge limit only on hardware that supports it.
- Wake-on-controller only where supported.
- Sleep/wake must preserve game, reader, and playback contexts as far as the hardware and application allow.
- Display-off/audio-only MUST be a first-class power mode distinct from system suspend.
- Power policy MUST distinguish Active, Display Off/Audio-only, Suspend, and Shutdown. Hibernate MAY be exposed only when supported and validated.
- The user MUST be able to configure short power-button press, lid-close, display timeout, and idle timeout separately.
- A short power-button press MUST NOT be interpreted as a long-press emergency shutdown. Long-press safety behavior MUST remain available and MUST NOT be remapped to a media action.
- The device MUST show the current power state and explain unavailable states for unsupported hardware.
- Configurable wake sources MUST include only hardware-validated sources, such as power button, lid-open sensor, or controller wake.
- Wake-source policy MUST be configurable to prevent accidental wake and excessive battery drain.
- Critical battery policy MUST take precedence over user profiles and MUST protect data integrity.
- Suspend and resume transitions MUST be serialized; concurrent requests MUST be coalesced or rejected safely.
- The Power Service MUST expose the last suspend reason, wake reason, transition result, and failure reason to diagnostics where available.
- Battery drain during screen-off and suspend MUST be measured and bounded against per-device targets established by engineering.
- Actual audio playback during suspend MUST NOT be promised unless the hardware, firmware, audio path, and driver stack have been verified to support it. The default suspend policy is to pause media safely.
- Audio-only mode MUST keep the audio path and media session active while powering down display panels and reducing unnecessary rendering.
- Automatic suspend after media ends MUST be configurable and MUST not happen while a user-configured transfer or other protected activity is running unless the user explicitly allows it.

### 5.4.1 Power states and transition contract — P0

| State | Displays | CPU/application services | Audio playback | Input | Network/background work |
|---|---|---|---|---|---|
| Active | On | Normal foreground/background policy | Normal | Normal | Normal policy |
| Display Off / Audio-only | Off | OS and required services remain active; rendering is reduced | Continues for eligible handheld audio sessions | Approved hardware media keys and wake controls remain active; other input is filtered when locked | Configurable; battery-aware and throttled |
| Suspend | Off | Hardware-supported low-power suspend; processes are frozen or device-specific equivalent | Paused by default; continuation only if explicitly validated | Only configured wake sources | Paused unless hardware explicitly supports a wake-capable background task |
| Hibernate | Off | Memory state saved to persistent storage, then powered down; hardware/software-dependent | Stopped | Power-on/resume path | Stopped |
| Shutdown | Off | Services stopped and system powered down | Stopped | Power-on only | Stopped |

The UI MUST use these state names consistently. “Screen off”, “sleep”, “suspend”, “hibernate”, and “shutdown” MUST NOT be used interchangeably.

### 5.4.2 Display-off / Audio-only mode — P0

- A user MUST be able to enter Display Off/Audio-only manually through a hardware shortcut, Control Center, or configured power-button action.
- The mode MUST also be enterable automatically after display timeout when the configured policy permits it.
- All available displays MUST be powered off, not merely covered by a black overlay, wherever the display driver supports panel power control.
- Music, audiobook, and podcast sessions targeted to handheld audio MUST continue without interruption.
- Video playback MUST follow an explicit setting: keep audio-only, pause, or stop. The default SHOULD be pause unless the user selects audio-only video behavior.
- Game execution MAY continue only if the device profile supports it and the user policy permits it; rendering MUST be reduced or suspended where possible.
- Visualizers, animations, preview rendering, UI transitions, and nonessential GPU workloads MUST stop while the display is off.
- The audio engine, playback session, and global hotkey service MUST remain available.
- Approved media controls MUST work with the display off without waking the display.
- An explicit wake/display-on action MUST restore the prior screen and navigation context without restarting playback.
- If an incoming event requires user attention, the OS MUST follow Do Not Disturb and notification policy and MUST NOT wake the display unless configured.
- Entering Display Off MUST NOT be reported as system suspend to applications or diagnostics.

### 5.4.3 Suspend entry sequence — P0

Before entering actual suspend, the OS MUST:

1. Acquire a transition lock and reject or coalesce duplicate suspend requests.
2. Notify applications and background services of the impending transition.
3. Persist playback queue, current item, position checkpoint, playback target, and playback options.
4. Persist game/session metadata and request emulator-specific safe pause/checkpoint behavior where supported.
5. Persist reading position and pending library/settings metadata changes.
6. Flush critical database and filesystem writes.
7. Pause or checkpoint file transfers and downloads unless the exact hardware/network path supports safe suspend continuation.
8. Stop visualizers, indexing, metadata scraping, thumbnail generation, and other nonessential work.
9. Pause audio by default and release or prepare output devices for suspend.
10. Configure the validated wake-source set.
11. Request the platform suspend operation and record its result.

The OS MUST NOT claim that suspend succeeded until the platform confirms the transition or the resume path identifies a successful wake.

### 5.4.4 Resume sequence — P0

After resume, the OS MUST:

1. Detect and validate the resume result; identify failed or partial hardware restoration.
2. Reinitialize display panels and restore display configuration.
3. Reinitialize input devices and restore the active hardware mapping.
4. Re-enumerate audio outputs and restore the preferred route where still available.
5. Reconnect network services and network shares according to their retry policy.
6. Restore the OS shell and the last valid navigation context.
7. Restore the game/emulator session according to emulator and hardware capability.
8. Restore music/video/reader state according to the configured resume policy; do not silently resume audio when the user explicitly selected pause-on-wake.
9. Resume eligible transfer/background jobs only after their source and destination are validated.
10. Publish the final device, power, audio, playback, and storage state to all subscribed clients.

If any restoration step fails, the OS MUST preserve the last known-safe state, report a recoverable error, and avoid repeatedly crashing or attempting an unsafe resume loop.

### 5.4.5 Wake sources and wake policy — P0

- The Power Service MUST maintain a capability-based registry of supported wake sources.
- Each wake source MUST have an enabled/disabled setting where the hardware allows it.
- The UI MUST distinguish “wake the device” from “wake the display”. A media key may control playback without waking the display.
- Button events used to wake the system MUST be debounced and MUST NOT also trigger an unintended application action after wake.
- When wake is caused by a controller or lid event, the OS MUST record the wake source and suppress duplicate/replayed input events where necessary.
- A device MUST NOT advertise controller wake if the controller or hardware cannot wake it reliably.
- Wake policy MUST include a safe fallback to the power button.

### 5.4.6 Automatic power policies — P1

- Configure display-off timeout independently from suspend timeout.
- Configure optional suspend after a period in Display Off with no active protected activity.
- Configure optional suspend after the last media item ends or a sleep timer expires.
- Configure “keep screen on” policies per application category, without allowing an application to disable critical battery protection.
- Configure whether an active upload/download, game session, video, or audio session prevents automatic suspend.
- Warn before suspend when a non-resumable operation is active; allow the user to cancel or continue.
- Expose a clear “Never”, duration, or “After playback” choice where applicable.
- The OS MUST prevent contradictory settings from creating repeated wake/suspend loops.

## 5.5 Performance and thermal — P1

- CPU governor/profile where supported.
- CPU/GPU clocks and power limits only when safely exposed.
- TDP/power limit where supported.
- FPS limit and frame-time overlay.
- Per-game performance profile.
- CPU/GPU/RAM usage.
- CPU/GPU temperature where available.
- Fan control/curve where available.
- Automatic thermal protection MUST remain active and MUST NOT be disabled by a user profile.
- Background process/service status in Advanced Settings.

## 5.6 Controller and input — P0

- Global button remapping.
- Per-game button mapping.
- D-pad and analog test.
- Analog dead-zone and sensitivity calibration.
- Trigger calibration.
- Rumble toggle/intensity where supported.
- Gyroscope configuration where supported.
- Touch input toggle/calibration.
- External controller pairing and profile management.
- Hotkey configuration through the centralized Hotkey Manager.
- Global, application, per-game, and media-specific shortcut profiles.
- Single press, long press, double press, triple press, and modifier/chord bindings where supported.
- Configurable long-press threshold, repeat delay, and repeat interval within safe bounded ranges.
- Shortcut recording wizard that detects the physical control and checks for conflicts.
- Preview/test mode that allows the user to verify a mapping before saving.
- Restore per-device defaults and export/import user profiles.
- A visible conflict report for shortcuts that overlap with emulator, application, accessibility, or safety actions.
- Keyboard layout and on-screen keyboard settings.

### 5.6.1 Gaming and emulator settings visibility — P0/P1

The OS MUST provide a single global visibility policy for emulator configuration. Ordinary users MUST see a concise, safe settings experience by default; advanced settings MUST NOT clutter the normal game or console settings screens.

Global path: **Settings → Gaming → Emulator Settings Visibility**.

- `Show Advanced Emulator Settings`: OFF by default. When enabled, reveal the OS-provided advanced emulator controls for supported emulators/cores. This setting controls visibility only; it MUST NOT silently change emulator values.
- `Show Native RetroArch Settings (Expert)`: OFF by default. This option MUST remain hidden or disabled until `Show Advanced Emulator Settings` is enabled. When enabled, reveal the native RetroArch configuration entry in the RetroArch game menu and relevant emulator settings pages.
- The user MUST receive a plain-language explanation before enabling native RetroArch settings, including that some changes can affect compatibility, performance, input mappings, or whether a game launches.
- The global visibility setting MUST be respected consistently in Home, Gaming Center, per-console settings, per-game settings, and the in-game overlay.
- Hiding advanced settings MUST NOT reset, delete, or alter previously saved advanced values. It only hides their controls.
- Raw RetroArch settings MUST remain hidden by default on a fresh installation and after a factory reset unless the product's documented restore policy explicitly restores user preferences.
- A `Restore recommended settings` action MUST be available independently of the visibility toggles.
- Device safety controls, reserved OS hotkeys, thermal protection, filesystem protections, and required recovery settings MUST never become user-remappable or disappear through these visibility toggles.

The two toggles MUST be independent from the per-game/per-console setting scope. Enabling expert visibility globally does not mean every game inherits a different configuration.

## 5.7 Personalization — P1

- Light, dark, and high-contrast themes.
- Accent color.
- Theme selection and preview.
- Font selection/scale.
- UI density.
- Animation/reduced-motion setting.
- Boot animation selection.
- System sounds and sound packs.
- Home widgets and section order.
- Per-user custom wallpaper/background.

## 5.8 Language, region, and time — P0

- System language.
- Region and date/number formatting.
- Timezone.
- Automatic/manual date and time.
- NTP synchronization where network exists.
- Keyboard layout.
- Preferred subtitle language.
- Preferred audio language.
- Preferred metadata language and region.

## 5.9 Notifications — P1

- Central notification history.
- Low battery.
- Storage warnings.
- Completed/failed transfers.
- OS and app updates.
- Bluetooth/controller connection changes.
- Achievement unlocks.
- Network share disconnection.
- Dashboard pairing/login events.
- Do Not Disturb and per-category toggles.

## 5.10 Privacy and security — P0

- Screen lock/PIN where supported.
- Dashboard enable/disable.
- Dashboard credential rotation.
- Connected browser/session management.
- Revoke an individual session or all sessions.
- SSH enable/disable and key-based authentication where offered.
- Firewall/network exposure status.
- Telemetry/diagnostics opt-in or opt-out.
- Incognito browsing/play-history mode.
- Clear search, playback, and recent history.
- Recent Activity recording toggle, per-media-type history controls, retention period, and maximum recent-item count.
- App permissions and remote access controls.
- Lock-screen content visibility controls, including hide artwork/title/artist and disable lock-screen transport actions.
- Configure unlock method and pocket-protection behavior where supported.
- Lock state MUST NOT expose credentials, file operations, settings, or dashboard administration.

### 5.10.1 Lock and pocket settings — P1

- Manual lock/unlock.
- Optional automatic lock after display-off or inactivity.
- Configurable unlock button combination and optional PIN.
- Configure which media actions remain available while locked.
- Configure whether the touchscreen is ignored while locked.
- Configure whether media metadata and artwork are visible on the lock screen.
- Provide a failsafe local unlock procedure documented for each device model.
- A forgotten lock credential MUST NOT require destructive factory reset when an authorized local recovery method exists.

## 5.11 Storage — P0

- Internal storage capacity and usage.
- SD card detection, mount state, filesystem and free space.
- USB storage detection and safe eject.
- Storage analyzer.
- Cache cleanup.
- Thumbnail/artwork cache cleanup.
- ROM, BIOS, saves, music, video, books, photos and download location settings.
- Low-space warning thresholds.
- Format storage only through an explicit, destructive confirmation flow.

## 5.12 Updates, recovery, and about — P0

- OS update check/download/install.
- Stable/Beta/Development channels only if supported by the release process.
- Release notes.
- Update verification.
- Interrupted update recovery.
- Rollback to a known-good version where architecture supports it.
- App/emulator updates.
- Backup/restore settings and user data.
- Recovery mode and safe mode.
- Factory reset with clear data-retention options.
- Device model, OS version, kernel, firmware, licenses, and support information.

---

# 6. Gaming Center and Emulator Platform

## 6.1 Game library — P0

The game frontend MUST provide:

- Unified library across configured platforms.
- Platform browsing.
- Grid, list, carousel, wheel, and compact views.
- Game artwork, screenshots, videos, description, developer, publisher, genre, year, region, and platform metadata where available.
- Search and filters.
- Favorites.
- Recently played.
- A type-specific Recent Games list backed by the Activity History Service.
- Most played.
- Never played.
- Backlog/currently playing/completed status.
- Custom collections and smart collections.
- Franchise/series grouping where metadata supports it.
- Per-game launch settings.
- Per-game notes and rating.
- Game information page.
- Hide/unhide game.
- Broken/missing ROM indication.
- Random game selection.
- A successful game launch MUST create or update a game activity record. A launch attempt that fails before the emulator/game process starts MUST NOT be counted as a played session.
- Game activity MUST record the game, platform, emulator/core where available, launch time, last activity time, session duration, and whether the session ended normally, crashed, or was interrupted by power loss.
- The game Recent list MUST show the last played time and MUST offer Launch. A Resume action MAY be shown only when a compatible save state/session-restoration capability is actually available.
- Repeated sessions for the same game MUST update the item's recent summary rather than creating unlimited duplicate rows in the per-item Recent Games list. Individual sessions MAY be viewed in that game's activity details.

## 6.2 ROM/file scanning — P0

- Configure one or more ROM roots per platform.
- Scan internal storage, SD cards, USB storage, and authorized network folders.
- Detect new/removed files.
- Support platform-specific file extensions and archive formats.
- Support multi-disc organization and playlist formats where appropriate.
- Preserve records for content on temporarily absent media.
- Detect duplicate files by hash where practical.
- Detect unreadable/empty/truncated files.
- Batch import and refresh.
- Exclude selected directories and file types.
- Show scanning progress and failures.
- Do not automatically delete a library record merely because a removable card is absent.

## 6.3 Emulator Manager — P0

- Emulator catalog.
- Installed/not installed/broken status.
- Install, update, uninstall, and verify emulator packages.
- Display emulator version, source, license, supported platforms, and changelog.
- Stable/beta channel when provided.
- Rollback when package format supports it.
- Default emulator per platform.
- Alternate emulator per game.
- Core management for core-based systems.
- Per-emulator configuration.
- Per-platform configuration.
- Per-game overrides.
- Emulator logs and health checks.
- Dependency and executable validation.
- Detect missing runtime libraries.
- Do not download or distribute copyrighted game content or proprietary BIOS files.

### 6.3.1 Emulator selection per console and per game — P0

Users MUST be able to select the emulator used for each console/platform without editing configuration files or understanding emulator command lines.

#### Per-console default emulator

- From Gaming Center, the user MUST be able to open a console/platform page and select `Console Settings → Default Emulator`.
- Show only installed, validated emulators/cores that declare support for that platform by default. An `Show incompatible/experimental options` control MAY reveal other choices with a clear warning.
- Each choice MUST display its friendly name, emulator/core type, version, install/health status, compatibility status, and a short plain-language description.
- Identify one recommended option with a clear reason, such as best compatibility, best performance, or default supported option. Do not claim a recommendation without compatibility evidence.
- Provide `Use Recommended`, `Use This Emulator`, and `Manage Emulators` actions. The user MUST be able to return to the recommended/default option easily.
- Changing the console's default emulator MUST affect games on that console that inherit the console default. It MUST NOT overwrite explicit per-game emulator selections or per-game configuration profiles.
- The console page MUST make the current default and the number of games using an explicit override discoverable.

#### Per-game emulator override

- From a game's detail page, the user MUST be able to open `Game Settings → Emulator` and choose an installed compatible emulator/core for that game only.
- Show the effective emulator and where it comes from: `Game override`, `Console default`, or `System recommendation`.
- Provide `Use Console Default` to remove the game-specific emulator override.
- Changing a game's emulator MUST NOT silently delete saves, save states, BIOS files, controller mappings, or history.
- If save states or other emulator-specific data may not be compatible with the newly selected emulator/core, warn before launch and keep the original data unchanged.
- An emulator change MUST take effect on the next game launch unless the backend explicitly supports a safe live switch. The UI MUST state when a restart is required.
- The OS MUST validate required BIOS/runtime/dependencies and report actionable missing requirements before launch.

#### Selection precedence

The effective emulator selection MUST resolve as:

1. Explicit per-game emulator override.
2. Per-console/platform default emulator.
3. Global recommended emulator policy for the platform.
4. Validated system fallback, if one exists.

The UI MUST display the resolved selection, not merely the source configuration record. If no valid emulator is available, show a clear setup/error state instead of silently choosing an unrelated emulator.

### 6.3.2 Beginner-friendly emulator settings — P0

Every supported emulator MUST expose a beginner-friendly settings interface through a normalized OS settings layer. Average users MUST NOT need to open RetroArch, edit INI files, understand core terminology, or search technical documentation to change common visual and gameplay preferences.

The standard entry points MUST be:

- **Console Settings:** changes the default profile for games on one console/platform.
- **Game Settings:** changes the selected game's profile.
- **In-game Quick Settings:** provides the most common safe settings without leaving the running game.

The basic interface MUST use clear labels, concise descriptions, sensible defaults, visual previews where useful, and safe choices. Technical implementation names MAY be shown in an optional details field, not as the primary label.

#### Basic settings categories

Expose only settings supported by the selected emulator/core and hardware. A setting MUST NOT be shown as working when the backend cannot apply it.

| Category | User-facing setting | Required behavior |
|---|---|---|
| Graphics | Screen Resolution / Rendering Scale | Offer supported choices such as Original/Native, 2×, 3×, or 4× where applicable. Clearly distinguish emulator rendering scale from the handheld's physical display resolution. |
| Graphics | Aspect Ratio | Offer System Default/Original, platform-native ratio, 4:3, 16:9, and Stretch only when meaningful and supported. |
| Graphics | Screen Scaling | Offer Fit, Integer Scaling, Crop, or Stretch where supported, with a short explanation of distortion/cropping trade-offs. |
| Graphics | Image Filter | Offer simple choices such as Sharp/Nearest, Smooth/Bilinear, or emulator-supported equivalents. |
| Graphics | Screen Filter / Shader Preset | Offer a small curated list such as Off, LCD/Handheld, CRT, Scanlines, and Sharp. Names MUST describe the visual result rather than shader filenames. |
| Graphics | Shader Preview | Allow preview/compare and a one-action reset before saving. Clearly label performance/battery impact where known. |
| Performance | Performance Preset | Offer supported profiles such as Battery Saver, Balanced, and Performance. Explain likely trade-offs without promising a specific FPS unless validated. |
| Performance | Frame Rate / VSync | Provide a safe default and simple choices only when the emulator exposes reliable controls. Advanced timing options remain hidden by default. |
| Controls | Controller Layout | Select supported standard layouts and per-game mapping profiles with a visible preview. |
| Controls | Rumble | Enable/disable or set intensity where the hardware and emulator support it. |
| Audio | Game Audio Volume | Adjust the game's audio stream through the OS Audio Service; see the in-game mixer contract in section 6.7.1. |
| Gameplay | Rewind / Fast Forward | Expose simple toggles or speed choices only when supported and safe for the selected core. |
| Gameplay | Save/Load Behavior | Provide clear access to save states and autosave policy without exposing raw paths or core internals. |

The OS MAY provide a small set of one-tap picture profiles, for example `Original`, `Crisp Pixels`, `Handheld LCD`, and `CRT`. A preset MUST state the settings it changes and MUST NOT overwrite unrelated user settings.

#### Basic settings UX requirements

- Use one settings page with concise categories, not a long raw list of core options.
- Use friendly labels such as `Rendering Resolution` rather than ambiguous `Resolution` when the setting changes internal rendering only.
- Explain potentially destructive or quality-reducing choices before applying them, including Stretch, Crop, frame skipping, and high-cost shaders.
- Provide `Preview`, `Apply`, `Cancel`, and `Restore Recommended` behavior where a setting can visibly degrade the experience.
- Show whether a change applies immediately or requires restarting the game.
- Show a per-setting `Inherited from Console` or `Custom for This Game` indicator.
- Do not display unsupported options, empty controls, or controls that are merely decorative.
- If a selected filter/resolution is not supported, retain the previous valid value and explain why.
- Basic settings MUST be navigable entirely by controller; touchscreen is optional.

### 6.3.3 Settings scope, inheritance, and save behavior — P0

Every configurable emulator option MUST have a defined scope and inheritance rule. The UI MUST make it clear whether the user is changing one game or every game on a console.

#### Supported scopes

- **Global Gaming Defaults:** safe defaults used when neither a console nor game profile defines a value.
- **Console/Platform Profile:** settings inherited by games on one console/platform.
- **Per-Game Profile:** explicit overrides for one game.
- **Session-Only:** temporary changes for the current running session that are discarded according to the documented session policy.

#### Per-setting precedence

For each option independently, resolve the effective value in this order:

1. Per-game override.
2. Per-console/platform profile value.
3. Global Gaming Defaults value.
4. Validated emulator/core default.
5. OS-shipped safe fallback.

Profiles MUST be sparse overlays: a per-game profile stores only values explicitly changed for that game. Unchanged values continue to inherit from the console/global defaults. Changing a console profile MUST update inherited values for all games on that console without overwriting explicit per-game values.

#### Save-scope prompt

When a user changes a setting from a context where the scope could be ambiguous, provide an easy scope choice:

- `This Game Only` — save the changed values as overrides for the current game.
- `All Games on This Console` — update the console profile; explicit per-game overrides remain unchanged.
- `Only for This Session` — do not persist after the current game session ends.
- `Cancel` — discard pending changes.

From Console Settings, the default action is to save to that console profile. From Game Settings, the default action is `This Game Only`. The user MUST be able to see the selected scope before confirming.

#### Reset and migration

- `Reset This Game to Console Defaults` MUST remove only that game's overrides.
- `Reset Console to Global Defaults` MUST remove only the console profile values.
- `Restore Recommended for This Game/Console` MUST preserve unrelated settings and user data.
- Emulator updates or emulator/core changes MUST validate saved values against the new option schema.
- Unknown or unsupported values MUST be preserved in a recoverable backup/migration record where feasible, ignored safely at runtime, and reported to the user. They MUST NOT be silently applied to a different setting.
- Save states MUST be treated separately from emulator configuration and MUST NOT be overwritten or deleted when changing a profile or emulator.

### 6.3.4 Advanced emulator settings — P1

When `Show Advanced Emulator Settings` is enabled in global settings, the OS MAY reveal additional controls for users who understand emulator behavior. This remains an OS-curated interface, separate from raw RetroArch configuration.

Examples, only when supported:

- Custom internal rendering resolution/scaling factor.
- Custom aspect ratio, crop/overscan and viewport positioning.
- Integer scaling and pixel aspect ratio overrides.
- VSync, frame pacing, frame delay, frame limit, and permitted frame-skip controls.
- Threaded video or renderer selection.
- Shader chain selection, shader parameters, presets, and per-game shader overrides.
- Run-ahead, rewind buffer, latency reduction, and fast-forward behavior.
- Audio latency/buffer and synchronization options.
- Advanced controller dead-zone, analog sensitivity, turbo, and input-device mapping.
- Core-specific options surfaced through a documented capability schema.

Advanced options MUST include a plain-language description, supported range/options, current effective value, scope/inheritance source, restart requirement, and a reset action. The OS MUST validate values before saving and MUST NOT expose controls that can disable essential OS input, reserved hotkeys, safety policies, or recovery behavior.

### 6.3.5 Native RetroArch settings — Expert, hidden by default — P1

Native RetroArch settings are a separate expert-level feature and MUST be hidden by default.

- The native RetroArch settings/menu entry MUST appear only when the global `Show Native RetroArch Settings (Expert)` toggle is enabled in Settings → Gaming → Emulator Settings Visibility.
- The toggle MUST require `Show Advanced Emulator Settings` to be enabled first.
- When enabled, the OS MUST expose a clearly labeled `Native RetroArch Settings (Expert)` entry from the RetroArch in-game overlay and the relevant emulator configuration page.
- The OS MUST NOT expose this entry for non-RetroArch emulators or represent a different emulator's settings as RetroArch settings.
- Before first entry, show a warning that raw changes can affect compatibility, performance, controller mappings, audio/video output, core behavior, and game launch reliability.
- Preserve the native RetroArch configuration as a separate configuration layer from OS beginner/advanced profiles. Document precedence and synchronization; the UI MUST NOT silently overwrite the native config with OS defaults on every launch.
- OS-required hotkeys, reserved hardware safety controls, device display routing, and system-wide protections MUST remain owned by the OS. Native RetroArch mappings MUST NOT steal or duplicate OS-reserved input chords.
- Provide `Back Up RetroArch Configuration`, `Restore Previous Configuration`, and `Reset RetroArch Settings to Recommended` actions.
- Invalid configuration MUST be recoverable through a safe-mode/reset path that does not require a factory reset.
- Hiding the native settings toggle MUST hide the entry without deleting native RetroArch configuration.

### 6.3.6 Emulator settings capability contract — P0

- Each emulator/core adapter MUST publish a machine-readable schema of supported settings, types, labels, allowed values/ranges, defaults, scope support, apply timing, and dependencies.
- The OS settings UI MUST be generated from that schema through normalized beginner labels and curated option sets.
- Emulator/core-specific options that cannot be mapped safely to the normalized UI MUST remain in that emulator's advanced/native surface, hidden according to global visibility policy.
- Capability schema version and emulator/core version MUST be stored with each configuration profile.
- Unsupported or deprecated options MUST be detected before launch and handled through a visible warning and safe fallback.
- The emulator adapter MUST return the effective configuration and any rejected option with a machine-readable reason.

## 6.4 Launch manager — P0

- Resolve selected game to platform and launch profile.
- Resolve the emulator selection using per-game override > per-console/platform default > global recommended platform policy > validated system fallback.
- Resolve each emulator option independently using per-game setting override > per-console/platform profile > Global Gaming Defaults > validated emulator/core default > OS-shipped safe fallback.
- A profile MUST store sparse overrides rather than copying every inherited value.
- Validate emulator executable and required files before launch.
- Show an actionable error if launch cannot proceed.
- Track process/session identity.
- Detect normal exit, crash, forced termination, and device sleep.
- Return to the exact prior frontend location after exit.
- Prevent duplicate emulator instances unless explicitly supported.
- Preserve game history and playtime accurately.

## 6.5 BIOS Manager — P0

- Configurable BIOS directories.
- Scan BIOS directories.
- Expected-file rules by platform and emulator/core.
- Required, optional, and conditional BIOS classification.
- Filename checks.
- Hash verification using provider/database-defined algorithms and values.
- Known version/region identification when supported.
- Multi-file BIOS set validation.
- Duplicate detection.
- Status: Valid, Missing, Invalid, Unknown, Optional, Unsupported.
- Associate BIOS requirements with actual selected emulator/core.
- Show which games/platforms are affected by missing files.
- Rescan on request and after imports.
- Import wizard and instructions.
- Exportable diagnostic report.
- Unknown BIOS files MUST NOT be deleted automatically.
- Proprietary BIOS files MUST NOT be bundled with the OS.

## 6.6 Game compatibility center — P1

- Compatibility status per game and emulator/core.
- Distinguish official testing from community reports.
- Statuses: Verified, Playable, Minor Issues, Major Issues, Unplayable, Not Tested.
- Known issues and tested configuration.
- Device model and OS version association.
- Emulator version and core association.
- Performance notes and observed FPS where reports are available.
- User report submission must be optional and privacy-aware.
- Provide a reset-to-recommended-settings action without destroying user profiles.

## 6.7 RetroArch in-game OS menu — P0

The OS MUST provide an OS-native overlay while RetroArch is running. It MUST NOT require exiting RetroArch to access the menu.

Required entries:

- Resume Game.
- Quick Save.
- Quick Load.
- Save State Manager.
- Restart Game.
- Game Settings.
- Emulator/Core Settings.
- Controller Settings.
- Display/Aspect Ratio.
- Shader Settings.
- Audio Settings.
- Achievement panel.
- Screenshot gallery/capture.
- Music quick controls.
- Open full Music application.
- Exit Game.

### Save State Manager

- Multiple slots where supported.
- Quick save/load slot.
- Thumbnail preview where the emulator exposes one.
- Timestamp and optional note.
- Rename/delete state.
- Favorite state.
- Auto-save on exit where supported.
- Backup/restore.
- Clearly label core/version compatibility limitations.
- Never imply that a state is portable across incompatible emulator versions or cores.

### Overlay behavior

- Overlay open pauses gameplay by default; the user may configure supported alternatives.
- Resume returns to the exact running session.
- Opening Music MUST NOT terminate or relaunch RetroArch.
- Opening another approved application MUST preserve the game process/session.
- Back MUST restore the previous navigation context.
- If memory pressure requires suspending another app, the user must receive a clear, safe explanation.

### 6.7.1 In-game Quick Settings and three-channel audio mixer — P0

The OS-native in-game overlay MUST provide a fast, controller-first Quick Settings surface without requiring the user to exit the game or open the full Settings application.

#### Quick Settings sections

- **Audio Mixer:** always show the three required volume controls: Master Volume, Music Volume, and Game Volume.
- **Game Picture:** provide the most commonly used supported options, such as Rendering Resolution, Aspect Ratio, Screen Scaling, and Screen Filter/Shader Preset.
- **Performance:** provide a simple supported performance preset and any safe game-specific options selected for quick access.
- **Controls:** provide quick access to the current controller profile and approved remapping shortcuts.
- **Save/Load:** provide quick save/load and save-state manager access.
- **Game Settings:** open the beginner-friendly settings page for the current game, with the same entry available from the main in-game menu.
- **Advanced Emulator Settings:** show only when globally enabled.
- **Native RetroArch Settings (Expert):** show only for RetroArch and only when its separate global expert toggle is enabled.

The quick settings page MUST show friendly labels, current values, and whether a setting will apply immediately or after restart. It MUST avoid exposing raw emulator/core jargon in the default view.

#### Required three volume controls

When a game session is active, the Audio Mixer MUST show three separate, clearly labeled controls:

| Control | What it changes | Persistence and behavior |
|---|---|---|
| **Master Volume** | Overall handheld output level. It affects all local device audio streams, including game, music, and system sounds. | Global, persistent output setting. It is the final overall volume ceiling/control. |
| **Music Volume** | Music Player's audio stream while a game session is active. It MUST NOT change game audio or the Master Volume. | Temporary game-session override. Default is `Follow Master`. Any adjustment made here applies only while the game session is active. When the game exits, the override MUST be cleared and music MUST return to `Follow Master` so it follows the current Master Volume. It MUST NOT leak into normal music playback outside a game. |
| **Game Volume** | Audio stream produced by the active emulator/game. It MUST NOT change music or Master Volume. | Default is 100% of Master Volume. The user MUST be able to save it as a per-game override or as the console profile value using the standard save-scope prompt. If not explicitly saved, it is session-only. |

#### Mixer semantics

- Master Volume MUST be independent from Music Volume and Game Volume. Changing one slider MUST NOT write a value into either of the other two controls.
- Music Volume and Game Volume are stream gains relative to Master Volume. `100%` means the stream follows Master Volume at full relative level; `0%` mutes only that stream.
- The effective output for each stream MUST be bounded by the Master Volume setting and hardware/output safety limits. The mixer MUST prevent clipping and unsafe gain stacking.
- Master Volume changes MUST proportionally affect both music and game output while preserving their relative Music/Game gains.
- Music Volume MUST default to `Follow Master` at the start of each game session. Once the game exits normally, crashes, is forcibly terminated, or the device safely closes the session during shutdown, the temporary Music Volume override MUST be cleared and the music stream MUST follow Master Volume.
- If the game crashes while music continues, the Audio Service MUST still clear the game-session Music Volume override as part of game-session teardown.
- If the Music session stops while the game remains active, the Music Volume control MUST remain visible but be disabled with a clear `Start music to adjust` explanation. It MUST NOT alter the next unrelated music session.
- If the game audio stream cannot be isolated by the emulator/audio backend, the Game Volume control MUST be visibly unavailable with an explanation. The OS MUST NOT present a non-functional slider. Supported first-release emulator integrations SHOULD provide an isolated game audio stream so the three-control mixer works as specified.
- Physical volume buttons MUST adjust Master Volume by default. They MUST NOT silently adjust Music Volume or Game Volume unless the user explicitly assigns a shortcut.
- The mixer MUST be available while the game is running and while its OS overlay is open. Music controls remain globally available through the Now Playing surface and approved hotkeys.
- The current numeric/percentage level and the meaning of each control MUST be readable on small handheld displays without relying on color alone.

#### Game exit and handoff behavior

- On game exit, remove the game stream and its temporary mixer context.
- Clear the Music Volume session override and set its mode to `Follow Master` before returning the user to the frontend.
- The currently playing music track, queue, shuffle/repeat, position, output route, and playback state MUST remain unchanged unless the user selected a stop/pause action.
- Do not restore a stale music volume value from a previous game session.
- If another game starts immediately, the new session begins with Music Volume in `Follow Master` mode unless the user explicitly changes it again.
- A dashboard or external controller MAY observe the mixer state, but remote writes MUST follow session permissions and the same game-session scoping rules.

## 6.8 Music while gaming — P0

- Music playback MUST be a separate OS media session from game audio.
- In-game overlay offers play/pause, previous/next, seek, volume, shuffle, repeat, favorite, and current track information.
- Full Music application may be opened without terminating the game.
- User can browse albums, artists, tracks, and playlists while the game is suspended/paused according to policy.
- Returning to the game restores the same game session and same overlay/navigation context.
- User-configurable audio policy: Mix, Duck, Replace.
- Game audio and music volume MUST be independently adjustable through the three-channel in-game mixer defined in section 6.7.1.
- The music stream MUST be independently addressable from the emulator/game audio stream by the Audio Service.
- Music Volume is a temporary game-session gain and MUST return to Follow Master when the game session ends, including crash and forced termination paths.
- Game Volume changes MUST be session-only unless explicitly saved to the current game profile or console profile.
- Music queue MUST persist when the user moves between the overlay, full music UI, and game.

## 6.9 RetroAchievements — P1

- Connect/disconnect account.
- Store credentials securely.
- Display account/profile, points, unlocked achievements, recent activity, and game completion.
- Associate game identity with supported achievement sets.
- Show locked/unlocked/secret achievements and descriptions.
- Show achievement progress and points.
- Display in-game unlock notifications.
- Show Hardcore/Softcore mode and eligibility where supported.
- Show leaderboards/rich presence where supported.
- Cache metadata for offline viewing.
- Queue appropriate non-sensitive display state until online again.
- Clearly report unsupported emulator/core, unsupported game hash, authentication, and network problems.
- The product MUST use authorized RetroAchievements APIs/runtime integration and respect service terms.
- Achievements MUST NOT be fabricated or locally marked as official unlocks.

---

# 7. Music Player

## 7.1 Library — P0

Views:

- All Tracks.
- Albums.
- Artists.
- Album Artists.
- Playlists.
- Genres.
- Composers.
- Years.
- Folders.
- Recently Added.
- Recently Played.
- Favorites/Liked.
- Most Played.

Each view MUST have search, sort, filter, empty state, loading state, and item count where applicable.

## 7.2 Metadata and organization — P0/P1

- Read supported embedded metadata including ID3, Vorbis comments, FLAC tags, MP4/M4A tags, and other decoder-supported formats.
- Read embedded album art.
- Use configured neighboring cover files such as cover/folder/front images as fallback.
- Normalize unknown/missing artist and album values.
- Support multi-disc albums and track ordering.
- Support compilation/Various Artists albums.
- Edit title, artist, album, album artist, genre, year, disc number, track number, composer, and custom tags.
- Batch tag editing.
- Detect missing metadata.
- Detect possible duplicate tracks.
- Preserve original tags when the user has not requested an edit.

## 7.3 Playback — P0

- Play, pause, stop, previous, next.
- Seek.
- Queue view.
- Add to queue.
- Play next.
- Remove/reorder queue entries.
- Play from here.
- Shuffle.
- Repeat off/one/all.
- Gapless playback where supported.
- Crossfade where supported.
- Resume position for supported long-form audio.
- Playback history backed by the Activity History Service.
- Recently Played Tracks and Recently Played Albums views, with the active track/album clearly distinguished from historical items.
- Sleep timer.
- Playback speed where supported.
- A-B repeat.
- Background playback.
- Persistent queue.
- Autoplay/keep-playing option, disabled or configured by the user.
- Prevent repeated items in a generated continuation queue where practical.
- Playback MUST be owned by a background playback service/session, not by the lifetime of the Music application's UI process.
- Closing, hiding, or switching away from the Music UI MUST NOT stop an active session unless the user selects an explicit Stop/Exit Playback action.
- Music MUST continue in Display Off/Audio-only mode.
- Playback state and queue MUST survive screen-off, lock, app switching, and supported suspend/resume transitions.
- Playback MUST be independent of visualizer rendering; disabling the display or visualizer MUST NOT restart the decoder or audio stream.
- A player UI crash MUST NOT automatically terminate the audio service. The UI MUST reconnect to the canonical session after relaunch.
- If the audio service itself crashes, the supervisor MUST attempt a bounded recovery, restore the last safe checkpoint, and report whether playback resumed, was paused, or could not be recovered.
- On unexpected reboot, the OS MUST restore the prior queue and last known position as a recoverable session; automatic playback after reboot MUST be configurable and disabled by default unless explicitly enabled.
- Each track that successfully begins playback MUST create or update a music activity record containing track identity, album/artist context, playback start time, last activity time, and the best available completion/skip outcome. Queue position updates and heartbeat events MUST NOT create duplicate recent entries.
- Explicitly starting an album or playlist MAY create a container-level activity record; individual tracks MUST still be recorded as they begin playback. The UI SHOULD group related track activity when doing so improves readability, without hiding track-level history.
- Recently Played Music MUST support track and album filters and MUST show title, artist, album, artwork, and last listened time when available.
- Device removal or media-source disconnection MUST pause safely and preserve the queue and last confirmed position.
- Bluetooth route loss MUST follow the configured fallback policy and MUST NOT unexpectedly switch to speakers when privacy mode/pocket lock requires silence.

### 7.3.1 Background playback lifecycle — P0

- The Music UI and playback engine MUST have separate lifecycles.
- The Playback Session Manager MUST own session identity, state, target, queue, position, and control authority.
- The audio backend MUST run as a supervised OS service or equivalent managed process with least privilege.
- A UI process MUST be able to disconnect and reconnect without creating a duplicate playback session.
- The OS MUST distinguish Pause, Stop, Close UI, End Session, and Suspend as separate operations.
- Pause MUST retain the current item and queue.
- Stop MUST stop audible output while preserving or clearing the queue according to an explicit user action; it MUST NOT delete playlist data.
- Close UI MUST leave an eligible background session running.
- End Session MUST terminate the active playback session and release media resources.
- All state transitions MUST be observable by the OS shell, lock screen, Control Center, in-game overlay, and Web Dashboard.
- Frequent playback-position checkpoints MUST be throttled to avoid storage wear; the OS MUST checkpoint on track change, pause, stop, route change, sleep entry, and other safe boundaries.

### 7.3.2 Music in Display Off/Audio-only mode — P0

- Music MUST continue uninterrupted when the displays are powered off through the Display Off/Audio-only state.
- The user MUST be able to enter audio-only mode from Music, Control Center, the lock screen, and a configured physical shortcut.
- The music session MUST remain visible in system state even though no display is active.
- Audio-only mode MUST disable the visualizer by default and stop unnecessary UI/GPU work.
- User may configure whether music controls require the device to be unlocked; approved controls may remain available while locked.
- The system MUST preserve output route, equalizer profile, queue, shuffle/repeat state, and current position.
- A media-key command MUST NOT wake the display unless the mapping explicitly requests display wake.

### 7.3.3 Output route changes and headset controls — P0/P1

- Connect/disconnect events from wired and Bluetooth outputs MUST be delivered to the Audio Service.
- The user MUST be able to choose a route policy: automatic preferred device, stay on current route, or ask when a new device connects.
- When the active output disappears, the Audio Service MUST apply the selected fallback: pause, switch to built-in speakers, switch to another configured output, or remain paused pending user action.
- A privacy-sensitive mode MUST be available to prevent automatic switching to speakers when headphones disconnect.
- Bluetooth headset media keys MUST map to the canonical Playback Session Manager commands.
- Duplicate media-key events and key-repeat behavior MUST be normalized so one physical press does not cause multiple unintended track skips.
- If multiple media sessions exist, media-key routing MUST follow the documented active-session/audio-focus policy.

### 7.3.4 Sleep timer — P0/P1

The sleep timer MUST be a Playback Session Manager feature, not an application-local countdown.

Supported timer modes:

- Stop playback after a configured duration.
- Pause playback after a configured duration.
- Stop after the current track.
- Stop after the current album.
- Stop after the current playlist/queue.
- Stop at the end of the current audiobook/podcast chapter where chapter metadata exists.
- Optional “then suspend” action after playback stops.

Requirements:

- Presets SHOULD include 15, 30, 45, and 60 minutes; custom duration MUST be available within a documented safe range.
- The UI MUST show remaining time and timer mode.
- The user MUST be able to cancel, pause where meaningful, or extend the timer.
- An optional gradual volume fade MUST be configurable and MUST have a bounded duration and safe minimum volume.
- A sleep timer MUST survive application switching, screen-off, and lock state.
- Behavior when entering actual suspend MUST be explicit: the timer uses a monotonic/wall-clock policy documented by the implementation, and on wake it MUST calculate remaining time correctly.
- If the device reboots, the timer MUST NOT silently restart from its original duration. It may be restored only when a reliable expiry timestamp exists and the user has enabled timer persistence.
- If “then suspend” is enabled, the Power Service MUST validate active protected tasks before suspending.
- The user MUST be able to tell whether the timer will stop playback only or also suspend the device.

### 7.3.5 Audio focus and competing playback — P0

- The Audio Service MUST define focus requests and loss/gain events for music, game audio, video, system sounds, notifications, browser playback, and external media sessions.
- Supported policies MUST include Mix, Duck, Replace, Pause, and Reject, subject to backend capability.
- Focus policy MUST be configurable globally and may be overridden for specific application categories.
- Starting video playback while music is playing MUST follow the selected policy; the OS MUST NOT unpredictably mix or stop streams.
- Notification sounds MUST follow Do Not Disturb and the active focus policy.
- Game audio and music MUST have separately adjustable levels where the backend exposes independent streams.
- The OS MUST avoid double attenuation or duplicate focus handling between an application and the shared Audio Service.

## 7.4 Playlists — P0

- Create, rename, duplicate, reorder, and delete playlists.
- Add/remove tracks and albums.
- Add folder contents.
- Import/export M3U/M3U8 where supported.
- Smart playlists based on rules.
- Favorites/Liked playlist.
- Playlist cover/artwork.
- Playlist duration and track count.
- Playlist sync between handheld and dashboard.
- Deleting a playlist MUST NOT delete source audio files.
- Removing a track from an active queue MUST NOT silently rewrite the source playlist unless the user explicitly edits the playlist.

## 7.5 Equalizer and audio effects — P0/P1

- 10-band graphic equalizer.
- Parametric EQ MAY be provided as Advanced functionality.
- Presets: common genres plus user-defined presets.
- Preamp.
- Per-band gain.
- Bass boost.
- Balance.
- Limiter/clipping prevention.
- ReplayGain or supported loudness normalization.
- Crossfeed where supported.
- Compressor where supported.
- Resampler settings where supported.
- Output-device-specific presets.
- Save, rename, duplicate, import, and export presets.
- Reset to default.
- Avoid applying multiple gain/normalization stages without clear gain staging.
- Equalizer changes MUST not change video/game output unless the user explicitly selects a system-wide effect.

## 7.6 Visualization — P1

- Spectrum bars.
- Waveform.
- Oscilloscope.
- Circular spectrum.
- Particle/ambient effects.
- Retro/CRT-style visualizers.
- Album-art-reactive colors.
- Fullscreen mode.
- Dual-screen mode where supported.
- Controls for sensitivity, intensity, quality, FPS, and power use.
- Visualizer MUST reduce quality/FPS when power or thermals require it.

## 7.7 Lyrics — P1

- Embedded lyrics.
- External LRC.
- Synchronized lyrics.
- Plain lyrics.
- Manual editing.
- Offline cache.
- Provider integration only where permitted.
- Karaoke-style highlighting where timestamp data supports it.

## 7.8 Audio formats — capability-based

The player SHOULD support common formats including MP3, FLAC, WAV, AAC/M4A, ALAC, OGG Vorbis, Opus, WMA, AIFF, APE, and M4B, subject to decoder availability and licensing. Unsupported files MUST display a useful error identifying the unsupported format or decoder.

---

# 8. Video Player

## 8.1 Video library — P0/P1

- All Videos.
- Movies.
- TV Shows.
- Seasons and episodes.
- Folders.
- Playlists.
- Continue Watching.
- Recently Added.
- Recently Watched.
- Recently Played (where retained as a shared library label, it MUST map consistently to the relevant media type).
- Favorites.
- Collections.
- Search and filtering.
- Metadata and artwork where available.
- Video thumbnails and optional preview clips.
- Multi-part movie grouping where supported.

## 8.2 Playback — P0

- Play/pause/stop.
- Seek and timeline scrubbing.
- Previous/next item in queue/list.
- Playback speed.
- Fullscreen.
- Loop/repeat.
- Playlist/queue.
- Resume last position.
- Save timestamp bookmarks.
- Frame stepping where supported.
- A-B repeat.
- Screenshot capture where supported.
- Audio-only mode where useful.
- PiP/floating playback where window system supports it.
- Chapter navigation.
- Playback statistics and stream information.
- A video activity record MUST be created when playback successfully begins, not merely when a metadata/details page is opened.
- Video activity MUST record the video/episode identity, show/season context where available, playback start and last activity times, last confirmed position, duration, completion status, and last known percentage watched.
- Recently Watched MUST show resume position/progress and offer Resume, Restart, or Open Details actions as applicable.
- Repeated viewing sessions MUST update the per-video recent summary while retaining session history in the item's activity details.

## 8.3 Subtitle system — P0

- Embedded and external subtitle tracks.
- SRT, ASS/SSA, WebVTT, PGS, VobSub, and other decoder-supported formats.
- Automatic sidecar matching using configurable filename rules.
- Track selection.
- Preferred language ordering.
- Forced-subtitle preference.
- Enable/disable subtitles.
- Subtitle delay/synchronization.
- Position, font, size, color, outline, shadow, and background options where renderer supports them.
- Character encoding configuration for legacy text subtitles.
- Persist subtitle preferences globally and per-video.
- External subtitle discovery must not execute or interpret subtitle content as code.

## 8.4 Audio tracks — P0

- List available tracks with language, codec, channel count, and other metadata when available.
- Select track.
- Preferred audio languages.
- Audio delay.
- Downmix/output behavior where supported.
- Per-track selection persistence per video.
- Explain why a track is unavailable in browser playback if the browser cannot decode it.

## 8.5 Video processing — P1

- Hardware decoding where available.
- Software fallback where available.
- Renderer selection where supported.
- Aspect ratio.
- Crop/zoom.
- Rotation.
- Deinterlacing.
- Brightness, contrast, saturation, gamma.
- Video filters.
- Frame rate and dropped-frame statistics.
- Resolution, codec, bitrate, and decoder details.
- HDR/tone mapping only where hardware and renderer support it.
- Direct Play/Direct Stream/Transcode status in the web player.

## 8.6 Network playback — P1

- Play from SMB, FTP, SFTP, WebDAV, NFS, HTTP/HTTPS, and authorized DLNA/UPnP sources where supported.
- Configurable buffering.
- Reconnect/retry.
- Clear network error state.
- Do not silently download a very large remote file to internal storage to begin playback.

---

# 9. Books, PDF, Ebooks, Comics, and Manga

## 9.1 Supported formats — P0

- EPUB.
- PDF.
- CBZ.
- CBR.
- TXT.
- HTML/XHTML where supported.
- FB2/MOBI/DJVU only if the selected reader engine supports them and licensing permits.
- CBT/CB7 MAY be added as archive reader support.

## 9.2 Ebook reader — P0

- Reflowable EPUB text.
- Fixed-layout and scanned PDF page view.
- Single-page and continuous-scroll modes.
- Two-page spread where display permits.
- Fullscreen reading.
- Dark, light, sepia, and custom themes.
- Font family and size.
- Line height, margins, spacing, alignment, and columns where applicable.
- Brightness override while reading where supported.
- Page animation optional and disableable.
- Table of contents and chapter navigation.
- Page/percentage navigation.
- Search within document.
- Bookmarks.
- Last reading position.
- Reading progress persistence.
- Recent books and reading shelf, backed by the Activity History Service.
- A successful open of a readable document MUST create or update its activity record. Merely highlighting a row or opening a metadata preview MUST NOT count as reading activity.
- Reading activity MUST record book identity, author/series context where available, last opened and last meaningful reading times, last confirmed page/CFI/position, total page/chapter count where known, and percentage progress where calculable.
- Recently Read MUST show the most recent position and progress and offer Continue Reading, Restart/Go to Beginning, or Open Details as applicable.
- Reading progress autosave events MUST update the current activity summary without producing a new recent-list entry for every page or scroll event.

## 9.3 Annotation and reading tools — P1

- Text selection where document text permits.
- Highlight and underline.
- Notes and annotations.
- Multiple highlight colors.
- Export notes/highlights.
- Copy selectable text subject to document permissions.
- Dictionary lookup and offline dictionary where installed.
- Text-to-speech where available.
- Translation through configured providers, optional and network-dependent.
- Footnote and internal-link navigation.

## 9.4 Comic and manga reader — P0/P1

- CBZ/CBR/PDF image page reading.
- Right-to-left and left-to-right reading.
- Vertical strip/continuous reading.
- Single and double-page spread.
- Dual-screen layouts.
- Fit width, fit height, fit screen, and original size.
- Zoom and pan.
- 90-degree rotation.
- Page navigation and page counter.
- Page thumbnails.
- Crop margins and optional auto-crop.
- Bookmark and progress restoration.
- Configurable page transition.
- Button/gesture mapping.
- Preserve the last reading mode and direction per book/series.
- Opening a comic/manga and reaching a valid page MUST create or update a reading activity record.
- Comic/manga activity MUST retain series/volume/issue context, last confirmed page, reading direction, reading mode, last meaningful reading time, and progress when page count is known.
- Recently Read MUST include comics and manga alongside ebooks and PDFs, while allowing a separate Comics/Manga filter.

## 9.5 Browser reading

The web dashboard SHOULD provide EPUB/PDF/CBZ/CBR reading where browser-side engines support the format. Browser reading progress MUST synchronize with the handheld through the Bookmark/Progress Service. A format that cannot be rendered in the browser MUST offer download/open-on-handheld rather than a broken blank reader.

---

# 10. Photo Gallery and Full-Featured Photo Viewer

## 10.1 Library — P1

- All Photos.
- Albums.
- Folders.
- Favorites.
- Recently Added.
- Recently Viewed.
- Screenshots.
- Wallpapers.
- Tags and custom collections.
- Search by filename, metadata, album, date, and tags.
- Filter by format, dimensions, and date.
- Duplicate detection.

## 10.2 Viewer navigation — P0

- Open image fullscreen.
- Previous/next image in current folder, album, collection, or search result.
- First/last image.
- Image counter (for example, 23 of 150).
- Filmstrip or thumbnail navigator.
- Keyboard, controller, and touchscreen navigation.
- Slideshow with configurable interval and transitions.
- Hide/show control UI.
- Hide/show metadata.
- Configurable background color.
- EXIF orientation handling.
- Animated GIF playback where supported.

## 10.3 Zoom and pan — P0

- Zoom in/out.
- Fit screen.
- Fit width.
- Fit height.
- Fill screen/crop.
- Actual-size/100% view.
- Configurable zoom steps.
- Custom zoom percentage where useful.
- Pan while zoomed.
- Center image.
- Reset zoom.
- Persistent global zoom preference.
- Optional remember-last-zoom-per-image.
- Optional remember zoom per folder/album.
- Configurable behavior when navigating to the next image: reset, keep relative zoom, or restore that image's saved zoom.
- Pan position MUST be clamped to the new image bounds.
- Preserve zoom and pan when returning from the viewer's information/metadata panel.

## 10.4 Image operations — P1

- Rotate, flip, crop, resize, convert, and basic brightness/contrast/saturation adjustment.
- Save as a new file by default.
- Overwrite original only after explicit confirmation.
- Display dimensions, file size, format, date, EXIF and color-profile information when available.
- Set as wallpaper where supported.
- Batch copy/move/delete/tag/favorite.

## 10.5 Image formats

Support common formats such as JPEG, PNG, WebP, AVIF, GIF, BMP, TIFF, and RAW formats only where suitable decoders are available. Unsupported formats must be identified clearly.

---

# 11. Audiobooks and Podcasts

These are P1/P2 applications or modes that reuse the shared audio engine.

## 11.1 Audiobooks

- Dedicated library and author/series organization.
- Chapter navigation where chapter metadata exists.
- Remember position per book.
- Record audiobook sessions in Recent Activity with title, author/narrator, chapter, last confirmed position, playback time, and progress where available.
- Provide a Recently Played Audiobooks filter and a Continue Listening entry distinct from music tracks.
- Playback speed.
- Sleep timer and stop-at-chapter-end option.
- Configurable rewind/forward intervals.
- Skip silence where supported.
- Completed chapter/book tracking.
- Cover art and metadata.
- Bookmarks.

## 11.2 Podcasts

- RSS/Atom feed subscription.
- Episode list and descriptions.
- New episode notification.
- Manual/automatic episode download.
- Download queue and cleanup policy.
- Playback speed, skip silence, and configurable seek intervals.
- Episode bookmarks and progress.
- Offline playback.
- Transcript display where available.
- Record podcast episode playback in Recent Activity with show/episode identity, playback start, last confirmed position, completion state, and progress where available.
- Provide a Recently Played Podcasts filter and preserve episode history independently of feed refreshes or episode downloads.

---

# 12. Universal File Explorer

## 12.1 Storage sources — P0

- Internal storage.
- SD card(s).
- USB storage.
- SMB/Samba shares.
- FTP.
- SFTP.
- WebDAV.
- NFS where supported.
- Recent files.
- Favorites/pinned folders.
- Downloads.
- Shared folders.

Each source MUST display connection/mount state, read-only status, available space where measurable, and last error where relevant.

## 12.2 Browsing — P0

- Grid, list, and compact views.
- Folder tree and breadcrumb navigation.
- Back/forward navigation history.
- Tabs or split-pane mode MAY be provided.
- Sort by name, natural name, type, size, date, and modified date.
- Ascending/descending order.
- Group by type/date.
- Hidden files toggle.
- File extension visibility.
- Thumbnail previews.
- File/folder properties.
- Search within current folder.
- Filter by file type.
- Quick access/favorites.
- Folder item count and size where available.
- Read-only and unavailable status.

## 12.3 File operations — P0

- Copy files/folders.
- Move files/folders.
- Cut/paste.
- Rename.
- Duplicate.
- Delete to trash where supported.
- Permanent delete through explicit confirmation.
- Restore from trash.
- Create folder/file where supported.
- Multi-select, select all, invert selection.
- Batch rename/move/copy/delete.
- Compress and extract supported archive formats.
- Calculate folder size.
- Calculate hash (MD5/SHA-1/SHA-256 as selected).
- Open with/default application.
- Create shortcut/bookmark where supported.
- Properties and permissions where safe.

## 12.4 Conflict behavior — P0

When a destination already contains an item with the same name, offer:

- Replace.
- Skip.
- Keep both/auto-rename.
- Rename destination.
- Replace only if source is newer, where timestamps are reliable.
- Apply selection to all conflicts.

The UI MUST identify whether the operation overwrites data. Do not use destructive default behavior.

## 12.5 Transfer Manager — P0

- Queue multiple transfers.
- Show per-file and total progress.
- Show transfer speed and estimated remaining time where measurable.
- Pause/resume where protocol supports it.
- Cancel one/all.
- Retry failures.
- Preserve completed files when a batch fails.
- Resumable network copy where supported.
- Verify file size and optionally hash after transfer.
- Transfer history.
- Background transfer.
- Completion/failure notifications.
- Network disconnection handling.
- Low-storage handling.
- Safe removal detection.

## 12.6 Media-aware actions — P0

- Audio file: play, add to queue, edit tags, show album/artist.
- Video file: play, inspect tracks, open subtitles, add to playlist.
- EPUB/PDF: read, bookmark, show metadata.
- CBZ/CBR: open comic reader.
- Image: preview, slideshow, set wallpaper.
- ROM: show game information, launch, rescan metadata.
- BIOS: validate and show checksum status.
- M3U/M3U8: open/import playlist.
- Archive: browse/extract.

## 12.7 Safety

- Protect system directories from ordinary file operations.
- Require confirmation for permanent delete and format.
- Do not follow untrusted symlinks outside authorized roots.
- Do not expose arbitrary host filesystem paths to a web session.
- Sanitize archive extraction paths to prevent path traversal.
- Detect read-only filesystems and explain disabled operations.
- Warn before removing an SD card in use.

---

# 13. Universal Search

## 13.1 Search scope — P0

Search MUST cover:

- Games: title, alternate title, platform, metadata.
- Music: track, artist, album, album artist, composer, genre.
- Playlists: playlist name and optionally track membership.
- Videos: movie, show, season, episode, cast/director metadata where indexed.
- Books: title, author, publisher, series.
- Comics: series, volume, issue, author where indexed.
- Audiobooks: title, author, narrator.
- Podcasts: podcast and episode title.
- Photos: filename, album, tags, metadata where indexed.
- Files: filename, extension, directory path.
- Applications: installed app names.
- Themes: installed/available theme names when catalog is available.
- Achievements: achievement/game names when cached.
- Collections and user tags.

## 13.2 Search behavior — P0

- Search-as-you-type.
- Debounce to avoid unnecessary work.
- Partial matching.
- Case-insensitive matching.
- Typo tolerance/fuzzy matching.
- Alternate titles and aliases.
- Search suggestions.
- Search history with clear-history action.
- Recent queries.
- Category filters.
- Offline search.
- Search within a folder/library.
- Controller, keyboard, and touchscreen input.
- Stable result ordering while the user is navigating results.
- Result counts by category.

## 13.3 Search result actions

| Result | Quick actions |
|---|---|
| Game | Launch, favorite, configure, show in folder |
| Album | Play, shuffle, add to playlist |
| Artist | Play all, browse albums |
| Track | Play, play next, queue, favorite |
| Playlist | Play, edit, show details |
| Video | Play, resume, show details |
| Book/comic | Read, resume, bookmark |
| Photo | View, favorite, show in folder |
| File | Open, copy, move, properties |
| Application | Launch, uninstall/settings where allowed |

## 13.4 Indexing requirements

- Use a local index for low-latency search; SQLite FTS5 or an equivalent embedded index is acceptable.
- Incremental indexing MUST be used rather than rescanning every file on every query.
- Indexer MUST handle filesystem change events where available and periodic reconciliation for missed events.
- Removable-media content MUST be marked unavailable rather than deleted from search/history when the card is removed.
- Network entries MUST expose stale/offline state.
- Index rebuild and per-source exclusion settings MUST exist.
- Search MUST never expose content from a source the current user/session is not authorized to access.

## 13.5 Recent Activity and Cross-Media History — P0

The OS MUST provide one canonical Recent Activity system for the user's recently launched, played, watched, or read content. It MUST cover games, music tracks/albums, videos/movies/TV episodes, ebooks/PDFs, comics/manga, audiobooks, and podcast episodes. Photos and ordinary file opens MAY be added as separately configurable activity types, but MUST NOT crowd out the core entertainment history by default.

### 13.5.1 User-facing views

- **Recent Activity:** one chronological, cross-media view combining supported media types.
- **Recently Played Games:** game items ordered by last successful launch.
- **Recently Played Music:** tracks and optionally album-level entries, ordered by last playback start.
- **Recently Watched:** movies, TV episodes, and other videos ordered by last playback start.
- **Recently Read:** ebooks, PDFs, comics, and manga ordered by last meaningful reading activity.
- **Recently Played Audiobooks and Podcasts:** separate filters/views where those applications are enabled.
- The unified view MUST provide filters for Games, Music, Videos, Books, Comics/Manga, Audiobooks, and Podcasts.
- Users MUST be able to switch between a unified view and media-specific lists without losing their current sort/filter context.

### 13.5.2 Activity creation rules

- A game activity record MUST be created only after the selected game/emulator process successfully starts.
- A music track activity record MUST be created when a track successfully begins playback. Queue previews, selecting a row, browsing an album, or opening a metadata page MUST NOT count as listening.
- A video activity record MUST be created when video playback successfully begins. Opening a details page or preview MUST NOT count as watching.
- A book activity record MUST be created after the reader successfully opens and renders readable content. Merely highlighting a library item MUST NOT count as reading.
- A comic/manga activity record MUST be created after a valid page is rendered.
- Audiobook and podcast activity MUST be created when audio playback successfully begins.
- Failed launches and failed playback starts MUST NOT be counted as played/watched/read activity. They MAY be kept in diagnostics, but not in Recent Activity.
- Repeated activity for the same canonical media item MUST update its per-item recent summary; the per-item recent list MUST NOT create a new duplicate row each time the item is opened or played.
- The system SHOULD retain individual session/activity details for each item so users can inspect earlier sessions without cluttering the main recent list.

### 13.5.3 Meaningful updates and ordering

- Each activity summary MUST store the latest meaningful activity timestamp and, where applicable, the last confirmed position and progress.
- Meaningful activity includes a successful game launch, a media playback start, a successful reader open, and a user-initiated resume/restart action.
- Periodic playback heartbeats, autosave writes, UI redraws, metadata refreshes, and background sync events MUST NOT create new recent entries or continuously reorder the list.
- Progress snapshots MUST be updated using the canonical Playback Session Manager or Bookmark/Progress Service, then reflected in the activity summary.
- Recent Activity MUST sort by the latest meaningful activity timestamp in descending order by default, with a stable tie-breaker for equal timestamps.
- The OS MUST use one consistent timezone-aware display policy for timestamps while storing timestamps in an unambiguous machine-readable form.
- The list MUST remain stable while the user navigates it; a newly updated item MUST NOT unexpectedly steal focus or move under the user's selection. Refresh the visible order when the user returns, manually refreshes, or leaves the view, with a clear new-activity indicator where appropriate.

### 13.5.4 Per-media row content and actions

| Media type | Required visible information | Primary action |
|---|---|---|
| Game | Artwork, title, platform, last played time, last session duration where available | Launch; Resume only when a compatible resumable state exists |
| Music track | Artwork, track title, artist, album, last listened time | Play; optionally Play Next / Add to Queue |
| Music album | Artwork, album title, album artist, track count/year where available, last played time | Play Album / Shuffle Album |
| Video | Artwork, title, show/season/episode context where available, progress and last watched time | Resume / Restart / Details |
| Ebook/PDF | Cover, title, author, current chapter/page or percentage, last read time | Continue Reading / Open |
| Comic/Manga | Cover, series/volume/issue, current page and reading mode/direction where useful, last read time | Continue Reading / Open |
| Audiobook | Cover, title, author/narrator, chapter and position, last listened time | Continue Listening |
| Podcast | Show/episode title, episode artwork, position/progress, last listened time | Resume Episode / Restart |

- The UI MUST clearly distinguish unavailable items from deleted items.
- A Recent Activity item whose source is disconnected MUST remain visible with an unavailable indicator; actions requiring the source MUST be disabled with an explanation.
- If an item is renamed or its metadata changes, history MUST continue to resolve to the same stable media item ID and display the latest permitted metadata.
- If duplicate files are merged into one media identity, history MUST be reconciled without creating duplicate recent entries or losing session details.

### 13.5.5 Continue versus Recent

- Recent Activity is a history of what the user recently used; it MUST include items that are finished, paused, skipped, or no longer resumable.
- Continue Watching and Continue Reading are progress/resume views and MUST include only items with meaningful incomplete progress and a supported resume action.
- Continue Listening MUST distinguish an active music queue from a resumable audiobook/podcast position.
- Continue Playing MUST NOT imply that every emulator/game can resume from an arbitrary point. Show Resume only if a valid compatible save state or session-restoration mechanism exists; otherwise show Launch.
- Completing an item MAY remove it from a Continue section according to the completion policy, but MUST NOT remove it from Recent Activity.
- Restarting an item MUST update activity and progress according to the media-specific rules without deleting earlier activity session details.

### 13.5.6 Filtering, management, and retention

- Users MUST be able to filter by media type and sort by most recent activity; optional sort modes MAY include title, play/read count, or total activity duration where those metrics are reliable.
- Users MUST be able to remove one item from Recent Activity, clear one media type, or clear all activity history.
- Item removal and history clearing MUST require a clear, non-destructive confirmation where the user could reasonably confuse history with source content.
- Clearing activity history MUST NOT delete media files, library metadata, playlists, game saves/save states, achievements, bookmarks, canonical reading progress, or playback queues.
- The OS MUST offer history recording On/Off and retention options. Supported retention choices SHOULD include 30, 90, 180, and 365 days, plus Keep indefinitely.
- Keep indefinitely SHOULD be the default local-device behavior so the list does not silently lose older history; users MUST be able to choose a shorter retention period.
- A configurable maximum number of recent items MAY be offered in addition to age-based retention. Pruning MUST affect activity history only.
- History MUST be stored locally and MUST remain available offline.
- Recording activity MUST be best-effort and non-blocking: a history database or indexing failure MUST NOT prevent a game from launching, music/video from playing, or a book from opening. The service SHOULD retry through a bounded durable queue and surface a diagnostic when an activity event cannot be persisted.
- The Activity History Service MUST use idempotent event keys and revisioned per-item summaries so process restarts, input repeats, network retries, and dashboard reconnects cannot generate duplicate recent entries.
- Activity History MUST respect Incognito mode and any global/per-media history-disable settings. While recording is disabled, no new records or summary updates may be created for covered media types.
- Re-enabling history MUST resume recording new activity and MUST NOT retroactively fabricate records for activity that occurred while history was disabled.
- Users MUST be able to export their own activity history through an authorized backup/export path; export MUST be optional.

### 13.5.7 Reliability and idempotency

- Activity events MUST carry a stable event ID or idempotency key. Replaying the same event MUST be safe and MUST NOT increase play counts or create duplicate sessions.
- The service MUST associate events with the relevant playback/game/reading session where available and MUST distinguish a new session from an update to an existing session.
- Activity persistence MUST be asynchronous or otherwise non-blocking to the user's primary action. A slow or unavailable history database MUST NOT delay game launch, playback start, or reader navigation beyond a bounded implementation-defined threshold.
- Failed persistence SHOULD be retried through a bounded durable queue. Retry exhaustion MUST be visible in diagnostics without logging private media content unnecessarily.
- The Activity History Service MUST persist activity records and update their materialized per-item summary atomically, or provide a recoverable transaction/outbox mechanism.
- Clearing history MUST advance a canonical revision/tombstone so stale clients or delayed queued events cannot resurrect removed entries. A genuinely new user action after the clear operation MAY create a new activity record.
- Summary rebuilds MUST use retained source activity records and MUST preserve explicit user removals/clear markers until their synchronization and retention obligations are satisfied.

### 13.5.8 Dashboard and synchronization

- The dashboard MUST display the same canonical Recent Activity records as the handheld, subject to the authenticated session's permissions.
- The dashboard MUST support unified and per-media filters, per-item details, and authorized removal/clear operations.
- The dashboard MUST NOT maintain an independent history store or create duplicate activity records when playback controls are operated remotely.
- Dashboard playback/reading actions MUST be recorded once by the canonical Activity History Service on the handheld.
- When disconnected, dashboard clients MUST refresh from the canonical service on reconnect and MUST NOT replay stale local events as new activity.

---

# 14. Metadata, Artwork, and Scraper System

## 14.1 General architecture — P0

Create a provider-independent Metadata Service with adapters for individual providers.

The scraper MUST:

- Support multiple providers per media type.
- Allow provider enable/disable and priority ordering.
- Apply provider rate limits and quotas.
- Cache valid responses locally.
- Continue if one provider is unavailable.
- Show match confidence and allow manual selection.
- Preserve user-edited metadata and manually selected artwork.
- Track provider/source provenance for each field and asset.
- Support offline display of already cached metadata/artwork.
- Provide retry and failed-item reports.
- Respect API terms, licensing, attribution, and download restrictions.

## 14.2 Game metadata providers

Providers to evaluate, subject to current API terms and licensing:

- libretro-database (in use since 2026-12-13: names, year, developer, publisher, genre, players; no account).
- ScreenScraper (rejected 2026-12-13: needs registered app developer credentials).
- TheGamesDB.
- IGDB.
- SteamGridDB.
- LaunchBox Games Database.
- MobyGames.

Provider integration MUST use current supported API versions. Do not assume a public website permits unrestricted bulk scraping or redistribution.

## 14.3 Game artwork types

- Front box.
- Back box.
- 3D box.
- Cartridge.
- Disc.
- Screenshot.
- Title screen.
- Fanart.
- Clear logo.
- Marquee.
- Hero.
- Grid.
- Banner.
- Icon.
- Video preview.
- Manual where permitted.

Users MUST be able to select preferred artwork type per theme/platform and choose alternative images manually.

## 14.4 Matching priority

Use the strongest available identity first:

1. Existing provider record ID.
2. Provider-supported file hash/checksum.
3. Exact title plus platform.
4. Alternate title plus platform.
5. Region/release metadata.
6. Fuzzy title matching.

Low-confidence matches MUST be presented for review rather than silently applied.

## 14.5 Artwork controls

- Provider priority.
- Region preference.
- Language preference.
- Resolution preference.
- Artwork type selection.
- Maximum download size.
- Video preview download toggle.
- Concurrency and rate limiting.
- API credentials/configuration.
- Cache size/cleanup.
- Manual upload.
- Preview and compare alternatives.
- Set default.
- Restore prior artwork.
- Never overwrite user-customized artwork without explicit confirmation.

## 14.6 Batch scrape jobs

- Scrape all games.
- Scrape selected platforms.
- Scrape selected games.
- Scrape missing metadata only.
- Scrape missing covers only.
- Refresh outdated metadata.
- Select artwork types.
- Show estimated downloads where possible.
- Pause/resume/cancel.
- Retry failed items.
- Show per-item matching result and reason for failure.
- Export scrape report.

## 14.7 Other metadata providers

Evaluate providers separately for:

- Music: MusicBrainz, Cover Art Archive, and permitted tag providers.
- Movies/TV: TMDB and TVmaze.
- Books: Open Library and Google Books.
- Comics: appropriate licensed/compliant catalog providers.
- Podcasts: RSS/Atom feeds and embedded metadata.

Third-party provider terms and API credentials MUST be reviewed before enabling an integration in a distributed release.

---

# 15. Web Dashboard

## 15.1 Product definition — P0

The Web Dashboard is a first-class companion interface to the OS. It is not a separate media server with an independent library.

It MUST use the same shared services and canonical data as the handheld.

Supported browser form factors:

- Desktop browser.
- Tablet browser.
- Mobile browser.

Responsive layouts MUST preserve the same capabilities, with controls adapted to screen size.

## 15.2 Navigation

Recommended sections:

- Home/Device Overview.
- Recent Activity.
- Games.
- Music.
- Videos.
- Books/Comics.
- Photos.
- Files.
- Playlists.
- Achievements.
- Themes.
- Transfers.
- Search.
- Device Settings.
- Sessions/Connected Browsers.

The current playback player MUST remain accessible globally across dashboard sections.

## 15.3 Dashboard enable/disable — P0

- Dashboard is off by default on a fresh installation unless product policy explicitly changes this.
- User can enable/disable it from Settings and Quick Settings.
- Dashboard status is visible on the handheld.
- When off, the server MUST stop listening for dashboard requests.
- If no network address exists, dashboard remains configured but QR/address are unavailable and the UI explains why.
- If the configured port is occupied, show the failure and offer retry or port configuration.
- The dashboard MUST survive ordinary device restart only when the user has left it enabled.
- Incognito mode MUST stop accepting new dashboard connections and suspend the dashboard listener while enabled. The UI MUST show that remote access is unavailable because of incognito mode. On leaving incognito, the dashboard may resume only if it was enabled before incognito; credentials and active sessions must follow the documented session-revocation policy.

## 15.4 QR pairing and manual PIN — P0

### Pairing flow

1. User enables dashboard on the handheld.
2. OS starts the service on authorized LAN interfaces.
3. Handheld displays the reachable address and a QR code.
4. QR code opens that address and carries a short-lived, one-time pairing token.
5. Browser exchanges the token for its own session.
6. Token becomes invalid immediately after successful use or expiry.
7. Browser receives an authenticated session with a unique session ID.
8. Handheld displays a new-device-connected notification.

### Manual flow

- User enters the dashboard address in the browser.
- Browser requests the pairing PIN.
- PIN is rate-limited and can be rotated from the handheld.
- PIN MUST NOT be exposed in ordinary dashboard API responses after authentication.
- A successful manual login creates a browser session; it does not reuse the PIN as the session credential.

### Credential requirements

- Use a sufficiently long randomly generated PIN/token; default manual PIN SHOULD be at least six numeric digits unless legacy hardware/UI constraints require another documented value.
- QR token MUST be random, unpredictable, short-lived, one-time, and scoped to pairing only.
- QR token MUST NOT be the permanent PIN.
- Pairing token expiry SHOULD be approximately 60 seconds and MUST be configurable within a safe bounded range.
- Pairing credentials MUST be invalidated on rotation.
- Credential attempts MUST be rate-limited with progressive backoff.
- Brute-force attempts MUST be logged without recording the actual PIN/token.
- Dashboard session credentials MUST be stored in Secure, HttpOnly, SameSite cookies when browser architecture permits.
- CSRF protections MUST be implemented for state-changing HTTP operations.
- WebSocket connections MUST be authenticated and authorized.

## 15.5 Network security — P0

- Dashboard MUST bind only to explicitly authorized interfaces; LAN-only is the default.
- Public internet exposure MUST be disabled by default.
- Do not rely on a hidden URL as authentication.
- Use HTTPS/TLS when a trusted local certificate or secure device-pairing mechanism is available. If a local self-signed certificate is used, provide a clear trust/pairing flow; do not silently teach users to ignore arbitrary certificate warnings.
- If HTTP is retained for constrained offline LAN environments, clearly document the risk and restrict it to trusted local networks; never expose PINs or long-lived bearer credentials in URLs or logs.
- Validate Host and Origin headers to mitigate DNS rebinding and cross-site request attacks.
- Apply CORS allowlists; do not use wildcard credentialed CORS.
- Prevent path traversal and arbitrary filesystem access.
- Enforce per-session permissions.
- Rate-limit login, pairing, file listing, and upload endpoints.
- Apply request-size and upload-size limits.
- Do not expose shell/terminal or unrestricted admin endpoints in the normal dashboard.
- Log security events without secrets or media contents.

## 15.6 Session management — P0

- Show connected browser sessions and device labels where available.
- Show last activity and session creation time.
- Allow revoke-one-session.
- Allow revoke-all-sessions.
- Allow credential rotation.
- Expired/revoked sessions MUST immediately lose API and WebSocket access.
- One browser session MUST not be silently shared with unrelated browser profiles.
- Multiple authorized browser devices MAY connect simultaneously.
- By default, only one active dashboard tab per browser profile may own the interactive UI session. If the dashboard is opened in a second tab in the same browser profile, show a takeover prompt; after takeover, the previous tab becomes read-only/disconnected. Upload jobs already accepted by the server MUST continue independently of which tab is active.
- A browser session MUST be independent from the one-time QR pairing token and manual PIN. The session lifetime is configurable; expiration and revocation behavior MUST be visible to the user.
- Define a clear multi-controller policy for playback commands (latest valid command wins unless a session is explicitly designated controller).

## 15.7 Web Home / Device Overview — P0/P1

Display:

- Device online/offline status.
- Recent Activity with the same item identities, ordering, filters, availability state, and progress summaries as the handheld.
- Battery and charging status.
- Wi-Fi/network status.
- Internal and removable storage usage.
- Active application/game.
- Active media session and target.
- Current song/video/book and progress.
- Current playlist/queue summary.
- Upload/download activity.
- Connected browsers.
- CPU/RAM/temperature where safe and available.
- OS version/update status.
- Quick volume and brightness controls, subject to permissions.

## 15.8 Web Music — P0

Views:

- All Tracks.
- Albums.
- Artists.
- Album Artists.
- Playlists.
- Genres.
- Folders.
- Recently Added.
- Recently Played.
- Favorites.

Actions:

- Browse album/artist detail pages.
- Play album/artist/track.
- Shuffle album/artist/library.
- Add to queue.
- Play next.
- Remove/reorder queue.
- Create/rename/delete playlist.
- Add/remove/reorder playlist tracks.
- Favorite/unfavorite.
- Search music metadata.
- Show file location.
- Edit supported metadata with permission.
- Download a file only when permitted by dashboard policy.

The web player MUST show current album art, title, artist, album, progress, duration, play state, queue, shuffle, repeat, and selected playback target.

## 15.9 Web video — P0/P1

- Browse All Videos, Movies, TV Shows, Seasons, Episodes, folders, recent, favorites, and continue watching.
- Show thumbnails and metadata.
- Play on handheld or in browser.
- Remote controls for handheld video.
- Browser player controls.
- Select audio and subtitle tracks where the target supports them.
- Subtitle delay and styling where supported.
- Chapter selection.
- Playback speed.
- Resume position.
- Show codec, resolution, and playback mode.
- Show Direct Play/Direct Stream/Transcode or unsupported-codec status.
- Do not claim browser support for formats the browser cannot decode.

## 15.10 Web Books and Photos — P1

- Browse books, comics, and reading progress.
- Open supported EPUB/PDF/CBZ/CBR in browser.
- Synchronize reading progress and bookmarks.
- Browse photo albums and folders.
- Fullscreen image viewer.
- Previous/next, zoom/pan, fit modes, and metadata.
- Download originals where authorized.

## 15.11 Web File Explorer — P0

- Browse authorized internal storage, SD cards, USB storage, and configured network shares.
- Grid/list views.
- Breadcrumbs and folder navigation.
- Search, sort, filter, and preview.
- Upload/download.
- Create folders.
- Copy/move/rename/duplicate/delete.
- Archive extraction where supported.
- Multi-select and batch operations.
- File properties and storage status.
- Show read-only/unavailable source state.
- Never expose system directories outside an explicit privileged feature.

## 15.12 Upload Manager — P0

- Drag/drop and file picker.
- Multiple-file upload.
- Folder upload where browser supports it.
- Select destination storage and directory.
- Upload queue.
- Concurrent upload setting with safe default.
- Progress, bytes transferred, speed, and remaining time where measurable.
- Pause/resume where supported.
- Cancel one/all.
- Retry failed upload.
- Resumable/chunked upload for large files.
- Duplicate/conflict handling.
- Server-side file-size and free-space checks.
- Verify completed file size and optional checksum.
- Handle browser refresh/disconnect without corrupting completed files.
- Show upload history.
- Automatically enqueue newly uploaded media for library indexing.
- Show indexing status separately from transfer completion.

## 15.13 Web Global Search — P0

The web dashboard MUST use the same search service/index as the handheld. Search games, music, albums, artists, tracks, playlists, videos, shows, books, comics, photos, files, apps, themes, and cached achievements.

Results MUST include type, title, artwork/icon, relevant secondary metadata, availability state, and context-appropriate quick actions.

## 15.14 Remote settings — P1

Allow only safe, explicitly authorized settings to be changed remotely:

- Handheld volume.
- Browser playback volume.
- Brightness.
- Theme.
- Dashboard settings.
- Selected user preferences.
- Network status display.
- Device sleep/restart only with confirmation and clear warning.

Sensitive network/security, firmware, factory reset, and unrestricted system administration MUST remain local or require an explicit elevated confirmation flow.

---

# 16. Playback Sessions, Synchronization, and Handoff

## 16.1 Core rule

There MUST be one canonical Playback Session Manager. Music, video, audiobook, podcast, and game-audio integration MUST use the shared session/event model. The service must distinguish media item, playback session, output target, and controlling client.

## 16.2 Playback targets

- Handheld audio/video output.
- Browser playback output.
- Other explicitly paired output targets only if the feature is implemented and secure.

## 16.3 Required session state

Each session MUST expose, where relevant:

- Session ID.
- Media item ID.
- Media type.
- Source ID and file availability.
- Playback target.
- Current state: idle, loading, playing, paused, buffering, stopped, ended, error.
- Position and duration.
- Playback rate.
- Volume for the target output.
- Queue and queue revision.
- Shuffle and repeat mode.
- Selected audio/subtitle track.
- Selected chapter.
- Current controller/session identity.
- Last updated timestamp/revision.

## 16.4 Handoff behavior — P0

### Handheld to browser

1. Browser requests playback on browser target.
2. OS validates target and media availability.
3. Current position and relevant playback settings are captured.
4. Handheld playback is paused/stopped according to media engine capabilities.
5. Browser starts from the captured position.
6. New target becomes authoritative.
7. Dashboard and handheld UI show the new target and state.

### Browser to handheld

1. Handheld/browser requests playback on handheld target.
2. Browser playback pauses/stops.
3. Handheld starts from the last confirmed position.
4. Audio/subtitle selections are restored where supported.
5. The OS reports unsupported track mappings rather than silently selecting the wrong language.

### Handoff failure

- If target cannot play the format, retain the original target and show the reason.
- If target starts but fails, offer retry or return to original target if still available.
- Never lose the last confirmed playback position.
- Do not create duplicate simultaneous playback unless the user explicitly selects multi-output playback.

## 16.5 Synchronization policy

Synchronize:

- Current media identity.
- Playback state.
- Position.
- Queue and queue order.
- Shuffle/repeat.
- Track selection where supported.
- Subtitle selection where supported.
- Playback speed.
- Chapter position.
- Bookmarks/progress.

Do not treat volume as one global value. Handheld master volume and browser output volume are independent. The dashboard must label each slider with its target.

Equalizer settings are target/output-specific unless the user explicitly chooses a system-wide effect.

## 16.6 Multi-client command policy

- Multiple dashboards MAY observe the same session.
- Any authorized controller MAY send commands unless a controller lock is enabled.
- The service MUST serialize conflicting commands.
- Commands MUST carry session ID and expected state revision.
- Stale commands MUST be rejected or reconciled with a clear result.
- Commands MUST be idempotent when practical (for example, `setPaused(true)` rather than ambiguous `togglePause`).
- The active controller and last command source SHOULD be visible.

## 16.7 Reconnection

- Browser reconnects using its still-valid session.
- Client requests canonical state after reconnect.
- Client MUST NOT assume its stale local state is correct.
- WebSocket event gaps MUST be resolved with a fresh state snapshot.
- A hidden/background browser tab may reduce update frequency, but it MUST not own or terminate handheld playback.
- Browser disconnection MUST NOT stop handheld playback.
- Browser-target playback behavior after browser closure MUST be explicit: pause and retain position by default; optional continue only if another valid browser/media target exists.

---

# 17. Shared Media Controls and Physical Buttons

## 17.1 Global Now Playing

A global Now Playing surface MUST display the active session regardless of the current application:

- Music track/artist/album.
- Video title and position.
- Audiobook title/chapter.
- Podcast title/episode.
- Playback target and state.

Common actions: play/pause, previous, next, seek, volume, and open full player where applicable.

## 17.2 Physical button mapping

The product MUST provide a centralized, configurable shortcut system through the Hotkey Manager. Proposed defaults must be validated per hardware model. The Hotkey Manager MUST operate independently of foreground application UI and remain available in Display Off/Audio-only mode. Example mapping:

- Short volume up/down: handheld volume.
- Long volume up/down: previous/next media where safe and not conflicting with native hardware behavior.
- Function/Menu: open Control Center/OS overlay.
- Function + D-pad: configurable navigation/quick controls.
- Dedicated game menu shortcut: open game overlay.
- Power: preserve hardware safety semantics; do not remap long press away from emergency power-off behavior.

The same physical input MUST not trigger both an emulator action and an OS action unintentionally. The OS must define input ownership and shortcut precedence.

## 17.3 Global Hotkey Manager — P0

The Hotkey Manager is a system service responsible for interpreting physical input and dispatching approved actions. Applications MUST NOT implement competing global hotkey daemons.

### Supported binding types

- Single-button press.
- Modifier + button chord.
- Multi-button chord where hardware supports simultaneous input.
- Short press.
- Long press.
- Double press.
- Triple press.
- Press-and-hold with controlled repeat.
- Release action where useful and supported.

Each binding MUST define its input device, button/chord, gesture type, target scope, action, priority, and conflict policy.

### Required behavior

- Global shortcuts MUST work from Home, applications, games, the lock screen where permitted, and Display Off/Audio-only mode.
- Hotkey recognition MUST not depend on a UI component being alive.
- The service MUST use stable hardware/input identifiers rather than assuming every device reports identical button codes.
- The capability registry MUST advertise which inputs and combinations are available on each model.
- Configurable thresholds MUST have safe bounded defaults; long-press recognition MUST suppress the short-press action unless the binding explicitly requests both.
- Double/triple press recognition MUST use documented timing windows and MUST not delay essential safety controls.
- Repeating volume actions MUST stop immediately on key release.
- A physical press MUST generate at most one accepted command for a given binding unless repeat is explicitly enabled.
- The service MUST debounce noisy hardware and suppress duplicate/replayed input after wake.
- The active binding profile MUST be visible in Settings and optionally in Control Center.
- A shortcut reference MUST be accessible without a keyboard or touchscreen.

## 17.4 Shortcut scopes and precedence — P0

The system MUST support these scopes, ordered from highest to lowest precedence unless a hardware safety rule overrides them:

1. Hardware/firmware safety controls, including emergency power behavior.
2. Explicitly configured global OS shortcuts.
3. Lock-screen-approved shortcuts.
4. Active OS overlay/Control Center shortcuts.
5. Active application shortcuts.
6. Emulator/game shortcuts.
7. Default navigation input.

The final precedence model MUST be recorded per hardware profile and exposed to QA.

- A shortcut consumed by a higher-priority scope MUST NOT also reach lower-priority scopes unless explicitly configured as pass-through.
- The user MUST be warned when an OS mapping shadows a game/application binding.
- The user MUST be able to disable or change a conflicting optional mapping.
- Essential power and emergency controls MUST not be shadowed by application mappings.
- While a game is active, the Hotkey Manager MUST distinguish OS-reserved chords from emulator inputs.
- If input ownership cannot be determined reliably, the OS MUST fail safely and preserve game input rather than dispatch an unintended destructive action.

## 17.5 Global media action registry — P0

The following canonical actions MUST be available where the active session supports them:

- Play/pause.
- Stop.
- Previous item.
- Next item.
- Seek backward/forward by configurable intervals.
- Volume up/down.
- Mute/unmute.
- Toggle shuffle.
- Cycle repeat mode.
- Favorite/unfavorite current item.
- Display on/off.
- Open Now Playing/Control Center.
- Lock/unlock where permitted.

Unsupported actions MUST return a clear unsupported/no-active-session result and MUST NOT launch an unrelated app or modify another media queue.

## 17.6 Suggested default media mapping — hardware-dependent

The following is a recommended starting profile, not a universal requirement. Each device model MUST ship with a tested mapping and MUST expose its actual mapping in Settings.

| Input | Suggested action | Notes |
|---|---|---|
| Short Volume Up | Handheld volume + | Preserve native volume behavior |
| Short Volume Down | Handheld volume - | Preserve native volume behavior |
| Long Volume Up | Next track | Only if it does not conflict with native hardware handling; configurable |
| Long Volume Down | Previous track | Only if it does not conflict with native hardware handling; configurable |
| Function + D-pad Left | Previous track | Global media shortcut |
| Function + D-pad Right | Next track | Global media shortcut |
| Function + D-pad Up | Volume + | Optional shortcut |
| Function + D-pad Down | Volume - | Optional shortcut |
| Function + A | Play/pause | Must not trigger game A action when consumed globally |
| Function + B | Display on/off | Must not perform this while an unsafe operation requires visible confirmation |
| Function/Menu | Open Control Center | Return to prior application context on close |
| Dedicated game-menu key | Open game overlay | Preserve emulator session |
| Short Power | Configured display-off/sleep action | Per-device default; never remove long-press safety behavior |
| Long Power | Hardware-defined shutdown/emergency power behavior | Cannot be remapped to a media action |

The product MUST NOT assume that all listed buttons exist. Missing buttons MUST be omitted from that device's default profile.

## 17.7 Hotkeys while screen-off or locked — P0

- Approved media shortcuts MUST remain active in Display Off/Audio-only mode.
- Media shortcuts MUST be routed to the active eligible session without waking the display by default.
- Volume keys MUST continue to adjust the selected handheld output while the display is off.
- Previous/next/play-pause actions MUST update the canonical session state and all connected observers.
- Pocket protection MUST filter all non-approved input.
- A button press that wakes the device MUST NOT also trigger an unintended media command unless the device profile explicitly defines that combined behavior.
- While locked, destructive actions, app launch, library navigation, and settings changes MUST be rejected.
- The OS MUST provide feedback through a brief vibration/LED/audio cue only where available and allowed by the active privacy policy.

## 17.8 External media keys — P0/P1

- Standard Linux media-key events from supported keyboards, Bluetooth headsets, controllers, and wired headsets MUST be normalized into canonical media commands.
- The active session selection MUST use the Audio Service focus/active-session policy.
- If two sessions compete, the service MUST have deterministic routing and expose the selected target in diagnostics.
- Duplicate key-down, key-up, repeat, and reconnect events MUST be handled to avoid double skipping or stuck volume changes.
- Disconnecting a headset MUST release any held/repeating key state.
- Hardware media keys MUST continue to work when the Music UI is closed.

---

# 18. Network Sources and Remote Storage

- Add/edit/remove a network source.
- Protocol, host, port, path/share, username, authentication method, and display name.
- Test connection before saving.
- Store credentials in protected system storage.
- Do not log passwords, tokens, or private URLs containing credentials.
- Support read-only sources.
- Support reconnect and disconnected state.
- Show source latency/status where measurable.
- Allow sources to be browsed through File Explorer and indexed by selected libraries.
- Allow streaming directly where supported.
- Avoid downloading an entire remote library merely to browse metadata.
- Define behavior for stale/offline network media records.
- Provide per-source indexing and cache policy.

---

# 19. Web Dashboard API and Event Requirements

This section defines behavior, not a mandatory implementation framework.

## 19.1 API conventions

- Use versioned endpoints (for example `/api/v1/...`).
- Use consistent JSON envelopes and machine-readable error codes.
- Use pagination for large libraries and file listings.
- Use stable item IDs; do not use display names as identifiers.
- Validate all inputs server-side.
- Authorize every request against session permissions and source access.
- Include request IDs for diagnostics.
- Use ETags/revisions or equivalent for mutable resources.
- Provide explicit capability discovery for hardware/media formats.

## 19.2 Suggested API resource groups

- `/api/v1/device` — status, capabilities, settings-safe subset.
- `/api/v1/auth` — pairing, login, session, revoke.
- `/api/v1/library` — unified items and collections.
- `/api/v1/music` — tracks, albums, artists, playlists.
- `/api/v1/videos` — video library, tracks, chapters.
- `/api/v1/books` — books, reading progress, bookmarks.
- `/api/v1/photos` — albums, images, metadata.
- `/api/v1/games` — games, platforms, recent, favorites.
- `/api/v1/emulators` — installed emulators, compatibility, selection options, capability schemas, and safe configuration.
- `/api/v1/emulator-profiles` — global gaming defaults, per-console profiles, per-game overrides, effective settings, reset and restore-recommended operations. Raw RetroArch configuration access MUST be separately permissioned and hidden unless expert visibility is enabled locally.
- `/api/v1/bios` — validation results and import status.
- `/api/v1/achievements` — cached achievement/profile data.
- `/api/v1/files` — authorized listing and file operations.
- `/api/v1/transfers` — upload/download/transfer jobs.
- `/api/v1/search` — universal search.
- `/api/v1/activity` — cross-media Recent Activity, per-item activity summaries, item/session details, filters, history removal, and retention settings subject to session permissions.
- `/api/v1/metadata` — scraping and provider status.
- `/api/v1/themes` — installed themes and previews.
- `/api/v1/playback` — sessions, queues, commands, handoff.
- `/api/v1/power` — capability discovery, current state, allowed transitions, safe power requests, wake-source status; privileged/destructive operations require local confirmation or an explicitly authorized session.
- `/api/v1/hotkeys` — read active profile, list supported bindings, and update non-sensitive user-configurable mappings where permitted.
- `/api/v1/audio` — active outputs, route state, volume targets, audio focus, safe audio settings, and current mixer state. In-game mixer commands MUST identify the game session and target stream; Music Volume writes MUST be temporary and cleared on game-session teardown.
- `/api/v1/network-sources` — configured sources and status.
- `/api/v1/notifications` — event history.

## 19.3 WebSocket event groups

Suggested events:

- `device.status.changed`
- `device.capabilities.changed`
- `device.power.state.changed`
- `device.power.transition.failed`
- `device.power.wake.reason`
- `device.display.state.changed`
- `device.audio.output.changed`
- `device.audio.focus.changed`
- `device.audio.mixer.changed`
- `emulator.selection.changed`
- `emulator.profile.changed`
- `emulator.effective_settings.changed`
- `emulator.configuration.warning`
- `device.hotkey.profile.changed`
- `device.lock.state.changed`
- `storage.mount.changed`
- `network.connection.changed`
- `transfer.progress`
- `transfer.completed`
- `transfer.failed`
- `library.index.progress`
- `library.item.added`
- `library.item.updated`
- `library.item.removed`
- `metadata.scrape.progress`
- `metadata.scrape.completed`
- `playback.session.created`
- `playback.state.changed`
- `playback.position`
- `playback.queue.changed`
- `playback.target.changed`
- `playback.error`
- `playback.sleep_timer.changed`
- `playback.service.recovered`
- `playback.output.route.changed`
- `activity.record.created`
- `activity.summary.updated`
- `activity.record.removed`
- `activity.history.cleared`
- `activity.retention.changed`
- `achievement.unlocked`
- `notification.created`

Every event MUST include a schema version, timestamp, relevant stable IDs, and a state revision where appropriate.

## 19.4 Error response requirements

Errors MUST distinguish at minimum:

- Invalid input.
- Unauthorized.
- Forbidden.
- Not found.
- Conflict/stale revision.
- Unsupported operation.
- Unsupported format/codec.
- Source unavailable.
- Read-only source.
- Insufficient storage.
- Rate limited.
- Transfer interrupted.
- Provider unavailable/quota exceeded.
- Activity history disabled or unavailable.
- Hardware capability unavailable.
- Internal service error.

User-facing messages MUST explain the problem and next useful action without exposing secrets, stack traces, or raw internal paths unnecessarily.

---

# 20. Data Model Requirements

The exact database technology is an implementation decision. The logical entities below MUST exist, whether implemented as tables, documents, or equivalent structures.

## 20.1 Core entities

- `MediaItem`: stable ID, media type, title, source ID, source path/reference, availability, metadata reference, artwork reference, added/updated timestamps.
- `MediaSource`: stable ID, source type, mount/share reference, display name, connection state, permissions, cache/index settings.
- `Game`: media item reference, platform ID, release/region identity, emulator preference, compatibility metadata.
- `Platform`: stable ID, name, aliases, extensions, default emulator policy.
- `Emulator`: stable ID, version, install state, source, platforms/cores supported, executable/capability metadata.
- `EmulatorCapabilitySchema`: emulator/core ID and version, schema version, supported option definitions, types, labels, allowed values/ranges, dependencies, defaults, scope support, and apply timing.
- `EmulatorProfile`: stable ID, scope (`global`, `platform`, `game`, or `session`), scope reference, emulator/core ID, schema version, sparse option overrides, profile revision, and timestamps.
- `EmulatorSelectionPolicy`: platform/game scope, selected emulator/core, selection source, compatibility validation, and revision.
- `EmulatorEffectiveConfiguration`: game/session ID, resolved emulator/core, resolved option values, inheritance source per value, validation warnings, and effective revision.
- `BIOSFile`: detected file identity, path reference, size, hash, validation state, associated requirements.
- `Track`: media item reference, artist/album/album artist, track/disc number, duration, codec, sample rate, bitrate, tags.
- `Album`: stable ID, title, album artist, release year, genre, artwork, track references.
- `Artist`: stable ID, name, biography/provider metadata, album and track references.
- `Playlist`: stable ID, name, type, entries, order, owner, revision, timestamps.
- `PlaylistEntry`: stable entry ID, media item ID, position, optional per-entry metadata.
- `Video`: media item reference, duration, tracks, chapters, subtitle/audio preferences, metadata.
- `Book`: media item reference, author, format, page/chapter count, cover, metadata.
- `ReadingProgress`: book ID, position/page/CFI as applicable, reading mode, timestamp.
- `Bookmark`: media item ID, position, label, created timestamp.
- `Photo`: media item reference, dimensions, EXIF metadata, orientation, album/tag references.
- `PlaybackSession`: session ID, media item, target, state, position, queue ID/revision, playback options, controller, timestamps.
- `PlaybackQueue`: stable ID, entries, current index, shuffle/repeat state, revision.
- `ActivityRecord`: stable ID, idempotency/event key, media item ID, media type, activity type, source/session reference, started-at timestamp, last-meaningful-activity timestamp, optional ended-at timestamp, end reason, last confirmed position/progress snapshot, source availability snapshot, and privacy/retention metadata.
- `ActivityItemSummary`: stable media item ID, media type, latest activity timestamp, last known position/progress, activity count, aggregate duration where supported, completion state, and summary revision. This is the materialized per-item record used by Recent Activity lists.
- `ActivityHistorySettings`: enabled state, retention policy, maximum recent items, per-media-type visibility, incognito behavior, and clear-history preferences.
- `HotkeyProfile`: stable ID, device model/input profile, profile name, bindings, revision, active flag, timestamps.
- `HotkeyBinding`: stable ID, input identifier/chord, gesture type, scope, action ID, priority, repeat behavior, enabled state.
- `PowerPolicy`: stable ID, display timeout, suspend timeout, lid action, short power action, wake-source preferences, audio-only policy, battery behavior.
- `PowerTransition`: transition ID, previous state, requested state, result, trigger/source, timestamp, duration, failure code.
- `SleepTimer`: stable ID, session ID, timer mode, expiry policy, target action, fade settings, created/updated timestamps, status.
- `AudioOutputDevice`: stable ID, hardware identifier, device type, availability, capability metadata, preferred flag.
- `AudioProfile`: stable ID, output device ID/type, volume, mute, EQ/effects, route policy, privacy fallback policy.
- `ApplicationAudioPolicy`: application/category ID, volume where supported, focus behavior, mix/duck/replace/pause preference.
- `GameAudioProfile`: optional per-game or per-console Game Volume override, stream identity, and revision.
- `InGameMixerState`: active game session ID, Master Volume reference, Game Volume effective gain/source, Music Volume gain/mode (`follow_master` or `session_override`), current music session ID, and revision. The Music Volume override MUST be transient and MUST NOT be restored after game-session teardown.
- `LockPolicy`: lock activation policy, unlock method reference, allowed lock-screen actions, metadata visibility, pocket protection settings. Secrets MUST be stored separately in protected credential storage.
- `ArtworkAsset`: stable ID, file/cache reference, type, dimensions, provider, provider ID, source URL where permitted, checksum, user override flag.
- `MetadataFieldSource`: entity ID, field name, provider, provider record ID, retrieved timestamp, user override state.
- `Theme`: ID, version, assets, supported OS versions, capabilities, author, signature/status.
- `TransferJob`: ID, source/destination, operation, progress, state, retry information, result/error.
- `DashboardSession`: ID, device label, permissions, creation/last activity/expiry, revocation state.
- `AchievementRecord`: provider ID, game ID, achievement ID, unlock state/time, cached metadata, sync status.

## 20.2 Data integrity

- Stable IDs MUST survive rename and metadata edits.
- File path changes MUST update source references without creating duplicate media identities when identity can be established.
- Missing sources MUST not cascade-delete media history, playlists, bookmarks, or metadata.
- Activity records MUST reference stable media item IDs, not mutable filenames or display titles.
- Activity summaries MUST be rebuildable from retained activity records and current media/progress metadata.
- Progress snapshots in activity history MUST NOT replace the canonical Bookmark/Progress Service or Playback Session Manager state.
- Deleting a library record MUST be distinct from deleting its underlying file. Removing an activity record MUST be distinct from deleting media, playlists, bookmarks, game saves, or reading progress.
- Playlist deletion MUST never delete tracks.
- Artwork cache eviction MUST not erase user-uploaded source artwork.
- Schema migrations MUST be versioned and recoverable.

---

# 21. Synchronization and Conflict Resolution

## 21.1 Local-first model

The handheld's local database is canonical for device-local media and settings. The web dashboard is a client of that database. A browser's local state is a cache, not the source of truth.

## 21.2 Real-time sync

The web dashboard MUST receive changes for:

- Current playback state and position.
- Playlist changes.
- Library indexing results.
- Upload and transfer progress.
- Media metadata updates.
- Reading progress and bookmarks.
- Favorite/liked changes.
- Device availability and storage changes.
- Recent Activity events and per-item summary changes, subject to the device's history recording and privacy settings.
- Achievement notifications where online.

## 21.3 Conflict rules

- Playback commands: serialize by session revision; latest accepted command wins.
- Playlist edits: use revision checks; reject stale writes or merge non-conflicting entry operations.
- Reading progress: most recent valid position wins, but retain bookmark entries independently.
- Metadata: user overrides win over scraper values.
- Artwork: user-selected artwork wins over automatic scraper results.
- File operations: report destination conflicts; never silently overwrite.
- Settings: per-setting revisions or last-write-wins only for non-sensitive, non-destructive settings.
- Session/authentication: server is authoritative.
- Activity events MUST be idempotent using a stable event/idempotency key so reconnects, retries, or duplicate input events cannot create duplicate sessions or duplicate Recent Activity entries.
- The Activity History Service MUST own the canonical event timestamp and per-item summary revision. Delayed events MUST NOT move an item backward in time or overwrite a newer progress snapshot.
- History removal/clear operations MUST create a revisioned deletion marker or equivalent synchronization state so stale dashboard caches or queued events cannot silently recreate cleared history.

## 21.4 Cross-device/cloud sync

Cloud synchronization is not required for the first release. The data model SHOULD allow future synchronization of settings, playlists, reading progress, saves, and metadata without requiring a redesign. Do not implement cloud accounts or public relay services unless separately approved.

---

# 22. Themes, Extensions, and Community Ecosystem

## 22.1 Theme Center — P1

- Built-in themes: Minimal, Retro, Console, Arcade, Modern, Cinematic, Compact, and dual-screen optimized.
- Theme preview before applying.
- Custom colors, fonts, backgrounds, icons, artwork layouts, transitions, UI sounds, and widgets.
- Export/import themes.
- Update/uninstall/rollback themes.
- Theme compatibility metadata.
- Theme marketplace/catalog where available.
- Author, version, screenshot, supported resolution/aspect ratio, size, changelog, and license.

## 22.2 Theme safety

- Themes MUST use a constrained declarative format where possible.
- Theme packages MUST be validated and size-limited.
- Themes MUST NOT execute arbitrary shell commands.
- Theme assets MUST be sanitized/validated.
- Invalid theme MUST fall back to a safe built-in theme.

## 22.3 Extensions/plugins — P2

- Plugin catalog.
- Install/update/uninstall.
- Permission manifest.
- Version and OS compatibility.
- Signature/verification status.
- Resource limits where feasible.
- Disable/recovery mode.
- APIs must be versioned.
- Plugins MUST NOT receive unrestricted filesystem, network, or credential access by default.

---

# 23. Backup, Restore, and Recovery

## 23.1 Backup scope — P0/P1

Provide configurable backups for:

- OS settings.
- Power policies, display-off/suspend preferences, hotkey profiles, audio output profiles, and lock/pocket preferences (excluding secrets and hardware-bound identifiers that cannot be safely restored).
- Controller profiles.
- Emulator configuration.
- Game metadata and artwork references.
- Recent Activity and per-item history summaries, with an explicit option to exclude activity history from backups.
- Music playlists and custom tags.
- Video bookmarks and progress.
- Bookmarks and reading progress.
- Photo albums/tags/favorites.
- Theme configuration.
- BIOS inventory report, not copyrighted BIOS contents by default.
- Game saves and save states where selected.

## 23.2 Backup behavior

- Choose destination: internal, SD, USB, or authorized network location.
- Select backup categories.
- Show backup size estimate.
- Progress and verification.
- Versioned backup snapshots.
- Retention policy.
- Restore preview.
- Restore selected categories.
- Validate compatibility before restoring saves/configurations.
- Never overwrite current user data without explicit confirmation.

## 23.3 Recovery

- Safe mode.
- Recovery mode.
- Reset application settings.
- Restore last known-good update.
- Export support bundle.
- Explain what a factory reset will delete and what it will preserve.

---

# 24. Performance and Resource Management

The product targets constrained handheld hardware. Every subsystem MUST define a resource budget.

## 24.1 Performance requirements

- UI navigation MUST remain responsive while indexing or downloading metadata.
- Background scanning MUST yield CPU and I/O to active games and playback.
- Artwork/video thumbnail decoding MUST use bounded worker queues.
- Thumbnail generation MUST not run at full speed during active gameplay unless the user opts in.
- Search MUST use incremental indexes.
- Media metadata MUST be cached.
- WebSocket updates MUST be throttled/coalesced for high-frequency playback positions.
- Visualizers MUST offer low-power modes.
- File transfers MUST use bounded memory and stream large files instead of loading entire files into RAM.
- Video playback MUST prefer hardware decoding when suitable and available.
- Resource pressure MUST be observable and handled without corrupting the active game or media session.

## 24.2 Background policy

Define application states:

- Foreground.
- Background active (required for playback/transfer).
- Background suspended.
- Stopped.

The OS MUST distinguish an app's UI from its long-running service. Closing a player window MUST NOT necessarily stop a background playback session.

### 24.2.1 Background service lifecycle — P0

- Long-running playback MUST be owned by a supervised service/session, not a foreground window.
- Every background service MUST declare whether it is allowed in Active, Display Off/Audio-only, Suspend, and Shutdown states.
- Services MUST declare CPU, memory, I/O, network, and wake-lock requirements.
- Persistent wake locks or equivalent suspend blockers MUST be time-bounded, justified, observable, and released on completion/error.
- The OS MUST NOT allow an application to keep the device awake indefinitely without an explicit user-visible policy or system-critical reason.
- The Background Scheduler MUST prioritize active playback and game stability over indexing, scraping, thumbnails, and nonessential jobs.
- UI process termination MUST be handled separately from service termination.
- Background service restart MUST use bounded retries and backoff; crash loops MUST be stopped and reported.
- On service restart, clients MUST obtain a canonical state snapshot and MUST NOT replay stale queued commands.

### 24.2.2 Display-off workload policy — P0

While in Display Off/Audio-only mode:

- Display refresh, rendering loops, frame presentation, and visualizer rendering MUST stop.
- Display panels MUST be powered down through the supported driver interface.
- Active audio decode/output MUST continue for eligible sessions.
- Game rendering MAY be paused or reduced according to the device/game policy.
- File transfers MAY continue only when the user policy, battery state, thermal state, and storage/network capability permit.
- Indexing, metadata scraping, artwork downloads, preview generation, and nonessential scans SHOULD pause or be throttled.
- Periodic jobs MUST use bounded wakeups and MUST NOT repeatedly wake the display.
- The system MUST record the reason for any service that prevents suspend or keeps a hardware resource active.

### 24.2.3 Suspend blockers and safe work — P0

- The OS MUST maintain a registry of active operations that can block suspend, including non-resumable writes and explicitly selected background transfers.
- Every blocker MUST declare an owner, reason, start time, maximum duration, and release condition.
- A stuck or expired blocker MUST be canceled or escalated according to a documented recovery policy.
- No application may indefinitely prevent critical-battery suspend or shutdown.
- The user MUST receive a clear explanation when an operation blocks requested suspend.
- Database transactions and file transfers MUST have safe checkpoint/cancel behavior before suspend.

## 24.3 Thermal and battery policy

- Thermal protection is mandatory.
- Performance profiles may control power use but cannot disable safety throttling.
- Background indexing, visualization, and downloads may be throttled on battery or high temperature.
- User must be able to configure background transfer behavior on battery.
- Power policy must not silently destroy a game session or corrupt an in-progress file operation.
- The OS MUST measure and expose battery drain by coarse subsystem/category where reliable: display, audio, CPU/GPU, network, and background services.
- Battery diagnostics MUST distinguish active screen-on, Display Off/Audio-only, and Suspend measurements.
- Power profiles MUST include at least Quiet/Battery Saver, Balanced, and Performance where the hardware supports meaningful differentiation.
- Audio-only mode SHOULD select a low-power profile that preserves audio quality and playback stability while reducing unnecessary CPU/GPU/display activity.
- Battery saver MUST NOT silently disable the audio session, essential hotkeys, or critical notifications without explaining the effect.
- Thermal or critical battery overrides MUST take precedence over user-selected performance and background-transfer policies.

---

# 25. Security, Privacy, and Data Protection

## 25.1 Local security

- Restrict write operations to approved storage roots.
- Validate all paths after canonicalization.
- Prevent path traversal and symlink escape.
- Sanitize uploaded filenames.
- Validate archive extraction paths.
- Set safe file permissions on uploaded content.
- Do not execute uploaded files automatically.
- Do not parse media metadata using unsafe shell interpolation.
- Run provider and media parsing code with least privilege where practical.

## 25.2 Dashboard security

- LAN-only by default.
- Short-lived one-time QR pairing token.
- Separate manual PIN authentication.
- Rate limit authentication.
- Secure session cookie.
- CSRF and Origin/Host validation.
- WebSocket authorization.
- Per-session revocation.
- No credentials in logs, URLs, or error messages.
- Upload limits and streaming writes.
- Explicit permissions for sensitive operations.
- No public relay or internet exposure by default.

## 25.3 Privacy

- Playback history can be disabled.
- Search history can be cleared.
- Recent items can be removed without deleting source files.
- Recent Activity history MUST be configurable independently from playback progress, bookmarks, playlists, game saves, and achievement records.
- Users MUST be able to remove one item from Recent Activity, clear all activity history, or clear activity history for one media type.
- Removing/clearing activity history MUST NOT delete source files, game saves/save states, bookmarks, reading progress, playlists, metadata, achievements, or media library records unless the user separately selects an explicit action for those data types.
- Activity retention MUST be configurable, including an option to disable recording and bounded retention periods. The default local-device policy SHOULD retain activity indefinitely until the user removes it; the UI MUST explain that history is stored locally.
- Incognito mode must clearly define which records are not created. While enabled, the Activity History Service MUST NOT create or update game, music, video, book, comic, audiobook, or podcast activity records. It MUST NOT retroactively erase existing history when the mode is enabled or disabled.
- Disabling Recent Activity recording MUST prevent new activity records but MUST NOT silently delete existing history.
- Dashboard clients MUST honor the handheld's history/privacy policy and MUST NOT create a separate shadow history that bypasses it.
- Dashboard pairing events are visible to the device owner.
- Diagnostics/telemetry are opt-in unless required for local system operation.
- Any optional analytics must disclose what is collected and allow opt-out.

---

# 26. Accessibility, Localization, and Usability

- Full controller navigation.
- Touch support where available.
- Keyboard/mouse support in dashboard and advanced UI.
- Large text and UI scale.
- High contrast.
- Reduced motion.
- Colorblind-friendly indicators that do not rely on color alone.
- Screen reader support where platform permits.
- Subtitle customization.
- Reading-friendly fonts and spacing.
- Configurable controller shortcuts.
- Locale-aware sorting and text handling.
- Unicode support for filenames, tags, metadata, subtitles, and search.
- Correct text shaping for Arabic/Hebrew and other right-to-left scripts.
- Japanese, Chinese, Korean, Thai, Cyrillic, Greek, and Latin text support where fonts/renderers provide coverage.
- Do not assume every Han character should use Simplified Chinese glyph forms; select fonts and language metadata appropriately.

---

# 27. Diagnostics, Logging, and Support

## 27.1 Diagnostics UI — P1

- OS and kernel version.
- Device model and hardware capabilities.
- CPU/GPU/RAM status.
- Temperature/fan where available.
- Storage/mount status.
- Network interface status.
- Battery information where available.
- Current power state, last transition, last wake reason, active wake sources, and suspend blockers.
- Display panel power state and display-off duration.
- Active hotkey profile and shortcut service status.
- Active lock/pocket state.
- Audio output route, active streams, focus owner, per-stream state, and playback service health.
- Sleep timer state and expiry action.
- Running services.
- Active game/emulator.
- Active media session.
- Activity History Service status, recording enabled/disabled state, retention policy, last event timestamp, and recent event errors (without exposing private activity content in exported logs unless explicitly selected).
- Decoder/codec details.
- Transfer status.
- Error history.

## 27.2 Logs

- Structured logs with severity, subsystem, timestamp, and correlation/request ID.
- Configurable retention and size caps.
- Redact passwords, tokens, private URLs, and sensitive user content.
- User can export a support bundle.
- Logs MUST not contain media file contents.
- Crash reports MUST be inspectable before optional upload.

## 27.3 Hardware tests

Where supported:

- Display test.
- Audio test.
- Controller/button/analog test.
- Touchscreen test.
- Storage health/status.
- Network connectivity test.
- Battery/charging status.
- Sensor test.

---

# 28. Installation, First Boot, and Onboarding

## 28.1 First boot wizard — P0

The first boot flow MUST be short and skippable where safe:

1. Select language and region.
2. Confirm date/time/timezone.
3. Configure Wi-Fi or skip.
4. Detect storage and SD cards.
5. Explain default media/game directories.
6. Choose UI layout/theme.
7. Configure controller calibration if needed.
8. Explain dashboard pairing and security.
9. Introduce display-off/audio-only versus suspend behavior.
10. Show the detected default hotkey profile and allow the user to test or customize it.
11. Explain lock/pocket protection and lock-screen privacy.
12. Optional initial media scan.
13. Optional emulator/BIOS setup guidance.

## 28.2 Default directories

Default paths MUST be documented and configurable. Suggested logical roots:

- `Games/` or platform-specific ROM directories.
- `BIOS/`.
- `Saves/`.
- `Music/`.
- `Videos/`.
- `Books/`.
- `Comics/`.
- `Photos/`.
- `Downloads/`.
- `Playlists/`.
- `Artwork/`.
- `Backups/`.

The product MUST document the actual filesystem paths for each supported OS image and maintain backward compatibility when paths change.

## 28.3 Existing Banana Player compatibility

Where this OS incorporates the existing Banana Player implementation, preserve and deliberately migrate its established behavior rather than unintentionally removing it. Relevant existing behavior includes:

- Home/Continue/Recent concepts and per-media progress.
- Music browsing by Albums, Artists, Playlists, and Folders.
- Folder-based media browsing.
- Existing media metadata and adjacent-artwork fallbacks.
- Playlist/queue semantics and playback history.
- Photo navigation and image viewing.
- Existing dual-screen reading/manga behavior where applicable.
- Web dashboard pairing, file upload, file organization, playlists, and remote playback.
- Handheld/browser playback target switching.
- Separate handheld and browser output-volume controls.
- Existing controller shortcuts and OS quick-settings integration.
- Existing volume button behavior and any established Function/Menu combinations.
- Existing background media behavior and screen-off playback behavior where implemented.

Any behavior that is intentionally changed MUST be documented in a migration note and covered by regression tests.

---

# 29. Testing and Quality Requirements

## 29.1 Test layers

- Unit tests for service logic, file operations, playlist ordering, media-state transitions, permission checks, and metadata matching.
- Integration tests for service APIs, database migrations, WebSocket events, uploads, and playback handoff.
- UI tests for controller navigation and web responsive layouts.
- Hardware tests on each supported device model.
- Long-duration tests for playback, transfers, indexing, display-off operation, and sleep/wake.
- Hardware tests for global hotkeys, media keys, lock/pocket protection, power-button semantics, lid events, and wake-source reliability.
- Power-consumption tests in Active, Display Off/Audio-only, and Suspend states on each supported hardware model.
- Audio interruption, output route change, background service crash/recovery, and sleep-timer tests.
- Security tests for authentication, session revocation, CSRF, path traversal, archive extraction, upload validation, and access control.
- Regression tests for all existing Banana Player behaviors that are retained.

## 29.2 Required end-to-end scenarios

### A. Game and music

1. Launch a RetroArch game.
2. Open OS overlay.
3. Start music.
4. Open full Music application.
5. Change artist/album/playlist.
6. Return to the game.
7. Confirm same game process/session remains active.
8. Control music from overlay.
9. Pause music without pausing game audio.
10. Sleep/wake device and confirm defined restoration behavior.

### B. Dashboard pairing

1. Enable dashboard.
2. Scan QR from a phone on the same LAN.
3. Confirm login without manual PIN entry.
4. Reuse the same QR token and confirm failure.
5. Wait for token expiry and confirm failure.
6. Authenticate with manual PIN.
7. Revoke one browser session.
8. Confirm the revoked session loses REST and WebSocket access.
9. Rotate PIN and confirm prior sessions/tokens are invalidated according to policy.

### C. File upload and indexing

1. Upload multiple tracks and a folder from browser.
2. Interrupt network during one upload.
3. Resume or retry.
4. Confirm completed files remain intact.
5. Confirm incomplete file is not indexed as valid media.
6. Confirm completed music appears in Albums, Artists, Tracks, Search, and the handheld UI without manual rescan.
7. Confirm duplicate conflict behavior.

### D. Playback handoff

1. Play music on handheld.
2. Open dashboard and inspect active session.
3. Switch to browser playback.
4. Confirm track and position are preserved.
5. Change volume in browser.
6. Confirm handheld master volume is unchanged.
7. Switch back to handheld.
8. Confirm queue, position, shuffle/repeat, and available metadata state are restored.
9. Disconnect browser and confirm handheld session behavior.

### E. File operations

1. Copy and move files between internal storage and SD card.
2. Trigger destination conflict and test every option.
3. Rename, duplicate, delete, restore from trash.
4. Remove SD card unexpectedly during a read/write operation.
5. Confirm safe error handling and no silent data corruption.
6. Test read-only and disconnected network share behavior.

### F. Photo viewer

1. Open an image from a folder.
2. Zoom to 200%, pan, and navigate to next image.
3. Test reset/restore zoom policies.
4. Return to previous image and verify per-image persistence if enabled.
5. Rotate EXIF-oriented images correctly.
6. Test large images and unsupported formats.

### G. Global search

1. Search for a known game, artist, album, track, playlist, video, ebook, photo, and file.
2. Confirm category grouping and result actions.
3. Remove an SD card and confirm its results are marked unavailable rather than deleted.
4. Disconnect a network share and confirm stale/offline state.
5. Reconnect and confirm results recover.
6. Test Unicode, aliases, partial matches, and typo tolerance.

### H. BIOS and metadata

1. Scan valid, missing, incorrect-hash, unknown, and optional BIOS files.
2. Confirm BIOS requirements are tied to the selected emulator/core.
3. Scrape a known game from multiple providers.
4. Resolve ambiguous matches manually.
5. Select custom artwork.
6. Run another scrape and confirm custom artwork is preserved.
7. Simulate provider rate limit/outage and confirm fallback/reporting.

### I. Display-off and suspend/resume — P0

1. Start music playback and confirm queue, position, output route, and volume.
2. Enter Display Off/Audio-only mode.
3. Confirm every supported display panel is powered off.
4. Confirm music continues without a gap or session recreation.
5. Confirm visualizer/rendering workloads stop or reduce as specified.
6. Use approved physical media keys while the display is off.
7. Confirm media commands do not wake the display unless explicitly mapped to do so.
8. Wake the display and confirm the same navigation context, queue, position, and route remain active.
9. Enter actual suspend and confirm music pauses safely by default.
10. Wake through each supported source and confirm only the intended input is consumed.
11. Confirm game, reader, transfer, and dashboard recovery behavior matches the power-state matrix.
12. Simulate resume failure and confirm a safe recoverable state without data corruption or repeated crash loops.

### J. Global hotkeys and input precedence — P0

1. Test every shipped default shortcut on each hardware model.
2. Test single, chord, short, long, double, triple, and repeating input where supported.
3. Confirm long-press does not also execute short-press unless explicitly configured.
4. Confirm a chord consumed by the OS does not also trigger the emulator/application action.
5. Confirm emulator controls continue working when no OS shortcut is active.
6. Test conflict detection and profile reset/import/export.
7. Test media shortcuts from Home, Music, Video, RetroArch, another app, lock screen, and Display Off/Audio-only mode.
8. Confirm power safety controls cannot be shadowed or remapped away.
9. Confirm duplicate/noisy events do not cause multiple skips or stuck volume changes.

### K. Background playback and audio routing — P0

1. Start music and close the Music UI without selecting Stop.
2. Confirm the background playback service continues the same session.
3. Reopen Music and confirm it reconnects to the existing session without duplicating playback.
4. Crash/restart the Music UI and confirm the audio service remains stable.
5. Crash the audio service in a controlled test and verify bounded recovery and accurate session status.
6. Connect/disconnect wired and Bluetooth audio outputs.
7. Test all configured route fallback policies, including privacy mode that prevents unexpected speaker output.
8. Test Bluetooth headset play/pause/previous/next and duplicate-event handling.
9. Start a video while music is playing and verify Mix/Duck/Replace/Pause policy.
10. Confirm handheld output volume and browser output volume remain independent.

### L. Sleep timer and locked playback — P1

1. Configure each timer mode and verify exact expiry behavior.
2. Enter Display Off/Audio-only mode and verify the timer continues correctly.
3. Enter suspend and verify timer expiry behavior follows the documented monotonic/wall-clock policy.
4. Verify “stop playback” and “then suspend” are distinct outcomes.
5. Lock the device while music is playing and confirm playback continues.
6. Confirm only approved controls work while locked.
7. Confirm private metadata can be hidden and no sensitive settings/file operations are exposed.
8. Confirm unlock restores the prior context without starting another session.

### M. Unified Recent Activity and cross-media history — P0

1. Successfully launch a game and confirm it appears in Recent Activity and Recently Played Games.
2. Force a game launch failure before the process starts and confirm it is not counted as a played session.
3. Play multiple music tracks and confirm each track appears in Recently Played Music with correct track, artist, album, artwork, and last-listened time.
4. Start an album or playlist and confirm container context is represented according to policy without duplicating each track's history.
5. Start a video and confirm it appears in Recently Watched only after playback successfully begins.
6. Stop and resume a video; confirm last position, progress, and recent ordering update without duplicate list rows for the same item.
7. Open an ebook and a comic/manga; confirm each is represented in Recently Read with the correct page/CFI and progress.
8. Navigate pages and trigger autosave repeatedly; confirm this updates progress but does not create a new history item for every page/scroll event.
9. Confirm the unified Recent Activity view orders games, music, videos, books, and comics by their latest meaningful activity timestamp.
10. Verify every media-type filter and type-specific recent list.
11. Remove an individual item from history and confirm its media file, bookmarks, reading progress, game saves, playlists, and metadata remain intact.
12. Clear one media type and then all activity history; confirm the operation does not delete media or canonical progress.
13. Remove an SD card or disconnect a network share; confirm history remains visible as unavailable and recovers when the source returns.
14. Enable incognito mode, use every supported media type, and confirm no new activity records are created; disable it and confirm existing history remains.
15. Change retention/max-item settings and verify pruning affects only activity history.
16. Confirm handheld and dashboard display the same canonical history after reconnect, with no duplicate records from simultaneous clients.
17. Replay duplicate activity events and verify idempotency; deliver delayed events and verify newer timestamps/progress are not overwritten.
18. Clear history while a dashboard client is disconnected, reconnect it, and confirm stale cached events do not recreate cleared history.
19. Simulate Activity History database failure and verify game launch, playback, and reading continue without blocking while a bounded retry/diagnostic path operates.
20. Restore a backup containing activity history and verify history, media identity references, and source-unavailable states are preserved.

### N. Emulator selection, settings profiles, and in-game mixer — P0/P1

1. Open a console/platform settings page and confirm the user can select a compatible installed emulator without editing files or command lines.
2. Confirm each emulator choice shows name, version, installed/health state, compatibility status, and a concise description.
3. Change the console default emulator and confirm games inheriting that console default use the new selection on next launch.
4. Confirm games with explicit per-game emulator overrides remain unchanged when the console default changes.
5. Open one game's settings, select a different compatible emulator, and confirm the selection applies only to that game.
6. Select `Use Console Default` and confirm the game-specific emulator override is removed.
7. Confirm incompatible/uninstalled choices are hidden by default or clearly marked as unavailable/experimental when explicitly revealed.
8. Confirm the system validates BIOS, dependencies, and executable health before launching the selected emulator.
9. Change a basic setting such as Aspect Ratio or Screen Filter for one game and save as `This Game Only`; confirm another game on the same console is unaffected.
10. Change a console profile setting and confirm all inheriting games receive the new value while explicit per-game overrides remain unchanged.
11. Test `Only for This Session` and confirm the value is discarded when the game session ends.
12. Reset one game's settings to console defaults and confirm only that game's overrides are removed.
13. Confirm `Rendering Resolution` is clearly distinguished from physical display resolution and never changes the handheld panel mode unintentionally.
14. Preview and cancel a shader/filter change; confirm the saved configuration remains unchanged.
15. Confirm unsupported settings are not displayed as functional controls and invalid values are rejected with a useful explanation.
16. Confirm Advanced Emulator Settings are hidden by default and appear only after enabling the global visibility toggle.
17. Confirm Native RetroArch Settings are hidden by default, require Advanced Emulator Settings to be enabled, and are shown only for RetroArch when the separate Expert toggle is enabled.
18. Disable advanced visibility after configuring advanced values and confirm values remain stored but hidden.
19. Change a native RetroArch option, back up the config, reset it, and restore the backup. Confirm OS-reserved shortcuts and power safety controls remain protected.
20. Start a game with music playing and open the in-game mixer. Confirm Master Volume, Music Volume, and Game Volume are all clearly labeled and independently adjustable.
21. Change Master Volume and confirm both game and music output change proportionally while their relative gains remain unchanged.
22. Change Music Volume and confirm only the music stream changes; game audio and Master Volume remain unchanged.
23. Change Game Volume and confirm only the active game's audio stream changes; music and Master Volume remain unchanged.
24. Confirm Music Volume defaults to Follow Master at game launch and that 100% means full relative gain under Master Volume.
25. Change Master Volume while the game is active, exit the game, and confirm Music Volume returns to Follow Master at the current Master Volume without interrupting the current music track, queue, position, or route.
26. Repeat the game-exit test after game crash, forced termination, save-state exit, and shutdown preparation; confirm no stale Music Volume override remains.
27. Start a second game and confirm it begins with Music Volume set to Follow Master rather than the previous game's override.
28. Confirm Game Volume is session-only unless explicitly saved. Save it for one game and then for a console; verify profile inheritance and per-game override behavior.
29. Confirm physical volume buttons adjust Master Volume by default and never change Music/Game stream gains unless explicitly remapped.
30. Test a backend that cannot isolate game audio and confirm Game Volume is marked unavailable with an explanation rather than displaying a false working slider.
31. Confirm the in-game mixer is readable and fully operable with controller-only navigation on every supported screen size.
32. Confirm dashboard observers receive accurate mixer state and stale remote writes cannot restore a Music Volume override after the game has exited.

## 29.3 Release gates

A release MUST NOT ship with:

- Unrecoverable file-operation data loss.
- Dashboard authentication bypass.
- Broken game-session restoration in the primary supported flow.
- Persistent playback state corruption.
- An update path that can leave the device unbootable without recovery.
- Unhandled destructive actions.
- Unbounded background resource consumption.
- A known security issue permitting arbitrary remote filesystem access.
- Music stopping solely because its UI is closed or the display is powered off in Audio-only mode.
- A global hotkey collision that can trigger unintended destructive or conflicting actions.
- Power-button/long-press behavior that removes hardware safety semantics.
- A suspend/resume path that corrupts state or cannot recover safely from a failed transition.
- An unbounded suspend blocker or background service that can prevent critical-battery protection.
- A Recent Activity list that omits a supported media type, displays duplicate rows for one item in its per-item view, or loses history when removable media is disconnected.
- Clearing or removing activity history that accidentally deletes source media, bookmarks, reading progress, game saves, playlists, or metadata.
- Incognito mode or disabled history recording that still creates new activity records.
- A dashboard history implementation that diverges from the handheld's canonical Activity History Service.
- A supported console/platform cannot select a compatible emulator through the normal UI.
- Changing a console emulator/profile silently overwrites explicit per-game overrides.
- A per-game emulator setting change unintentionally affects other games.
- Basic emulator settings require users to edit raw configuration files or understand command-line/core terminology.
- Advanced emulator controls or native RetroArch settings are visible by default on a fresh installation.
- Native RetroArch settings can override or duplicate OS-reserved hotkeys or hardware safety controls.
- Invalid or incompatible emulator profile values prevent recovery or silently map to a different option.
- The in-game mixer does not expose the required Master Volume, Music Volume, and Game Volume controls for supported audio-separated emulator sessions.
- Changing Music Volume changes Game Volume or Master Volume, or changing Game Volume changes Music Volume.
- Music Volume remains attenuated after a game session ends through any exit/crash/termination path.
- Game exit interrupts or recreates the active music session solely to reset Music Volume.
- Physical volume buttons change Music/Game stream gains instead of Master Volume by default.

---

# 30. Delivery Phases

## Phase 0 — Platform foundation

- Linux boot and device detection.
- Hardware capability registry.
- Display/input/audio/storage/network/power services.
- Power-state machine with distinct Display Off/Audio-only and Suspend behavior.
- Global Hotkey Manager and per-device capability/input profiles.
- OS shell, lock/pocket protection, and navigation stack.
- Activity History Service foundation, canonical activity schema, and privacy/retention settings.
- Settings persistence.
- System diagnostics.
- Update/recovery architecture.

**Exit criteria:** Device boots reliably, all available hardware capabilities are detected, controller-first shell navigation works, and every supported device has validated display-off, suspend, wake, and global-input behavior.

## Phase 1 — Core gaming OS

- Gaming Center.
- ROM scanning and library.
- Emulator Manager.
- Beginner-friendly emulator settings UI and capability adapters.
- Per-console emulator selection and settings profiles.
- Per-game emulator overrides and settings profiles.
- Global visibility controls for Advanced Emulator Settings and Native RetroArch Settings (Expert).
- BIOS Manager.
- Game launch/exit lifecycle.
- RetroArch in-game menu.
- Game save integration.
- Initial themes.

**Exit criteria:** Users can scan legally acquired games, validate BIOS, select an emulator per console or per game, change common graphics/performance/control settings without editing raw configuration, save settings to the intended scope, access expert RetroArch settings only when globally enabled, use the three-channel in-game audio mixer, use the in-game menu, and return to the exact frontend context.

## Phase 2 — Core media experience

- Shared media library.
- Unified Recent Activity and per-media recent lists for games, music, videos, books, and comics.
- Activity recording hooks in game launch, music playback, video playback, and reading sessions.
- Music player and background playback service.
- Audio service with output routing, audio focus, and per-output profiles.
- Display Off/Audio-only music playback.
- Global Now Playing and media hotkey integration.
- Sleep timer and playback recovery.
- Video player.
- Ebook/PDF/comic reader.
- Photo viewer.
- Shared playback sessions.
- Global Now Playing controls.
- Global Search.

**Exit criteria:** Each media type works locally, media progress persists, switching applications preserves context, and music remains controllable with the display off and the Music UI closed.

## Phase 3 — File and network ecosystem

- Universal File Explorer.
- SD/USB management.
- SMB/FTP/SFTP/WebDAV/NFS as supported.
- Transfer Manager.
- Metadata/artwork scraper.
- Incremental indexing.
- Backup/restore.

**Exit criteria:** Users can move media into/out of the device, organize files safely, index new content automatically, and recover from interrupted transfers.

## Phase 4 — Web Dashboard

- QR/PIN pairing.
- Authentication/session management.
- Device overview.
- Recent Activity dashboard view backed by the same handheld Activity History Service.
- File explorer and resumable uploads.
- Music/video libraries.
- Remote playback controls.
- Playback target handoff.
- Playlist synchronization.
- Search.
- Books/photos web views.

**Exit criteria:** Browser and handheld use the same canonical library and playback sessions; the dashboard is secure, responsive, and supports reliable transfers.

## Phase 5 — Ecosystem and advanced capabilities

- RetroAchievements.
- Theme marketplace.
- Plugin SDK.
- Audiobooks/podcasts.
- Advanced visualization.
- Compatibility center.
- Community metadata reports.
- Optional cloud synchronization.

**Exit criteria:** Integrations are permissioned, versioned, resilient to provider outages, and do not compromise core OS stability.

---

# 31. Definition of Done

A feature is not complete merely because its main screen exists.

A feature is complete only when:

1. Its functional behavior matches this specification.
2. Controller, touch, and web input support are implemented as applicable.
3. Loading, empty, error, unsupported, and offline states exist.
4. Data is persisted and restored according to the defined policy.
5. It integrates with shared services rather than maintaining conflicting state.
6. Access control and input validation are implemented.
7. Background work has bounded CPU, RAM, storage, and network use.
8. Unit, integration, and relevant end-to-end tests pass.
9. It has been tested on every supported hardware profile affected by the feature.
10. User-facing documentation and release notes are updated.
11. Accessibility and localization behavior are verified.
12. Failure does not silently corrupt user data or destabilize the OS.
13. Recent Activity is recorded through the canonical Activity History Service, uses stable media identities, and is consistent across handheld and dashboard clients.
14. Recent Activity removal, retention, backup/restore, and Incognito behavior are tested and cannot delete or mutate canonical media/progress data unintentionally.
15. Emulator settings cannot be resolved to a visible source/scope or silently overwrite a more specific per-game override.
16. A normal user must edit raw RetroArch/configuration files to perform common supported tasks such as selecting an emulator, changing rendering scale, aspect ratio, image filter, or shader preset.
17. Native RetroArch expert settings are exposed by default or can bypass OS-reserved hardware safety and hotkey behavior.
18. In-game Master, Music, and Game volume controls do not have independent, tested stream semantics or Music Volume is not reset to Follow Master when the game session ends.

---

# 32. Open Implementation Decisions

These decisions must be recorded in an architecture decision record (ADR) before implementation reaches the affected subsystem. The product requirements above define expected behavior even when a specific implementation is not yet selected.

| Decision | Required investigation/output |
|---|---|
| Base distribution | Select supported Linux base, update model, package model, recovery model |
| Power-state implementation | Define supported hardware states, Linux interfaces, transition ordering, failure recovery, wake-source model, suspend blockers |
| Display-off implementation | Validate panel power-off and wake behavior for every supported display/driver; distinguish it from suspend |
| Audio-only operation | Define audio backend/service lifecycle, low-power policy, output route behavior, and media-session integration |
| Global hotkey interception | Define input capture point, evdev/controller integration, exclusive/pass-through policy, chord timing, and emulator interaction |
| Lock/pocket protection | Define lock state, allowed actions, failsafe unlock, and hardware-dependent accidental-input protection |
| Background service supervision | Define service ownership, restart budgets, state recovery, and safe behavior after UI/audio service crashes |
| Sleep timer clock policy | Choose monotonic/wall-clock semantics across suspend, clock changes, and reboot |
| Audio focus and routing | Define arbitration between music, games, video, system sounds, browser playback, and Bluetooth media keys |
| UI framework | Select shell/application framework and theme strategy |
| Audio engine | Select decoder/output/mixer stack and define audio-focus behavior |
| Video engine | Select playback/decoder stack and browser compatibility strategy |
| Emulator packaging | Define package sources, sandboxing, core management, rollback |
| Emulator configuration schema | Define normalized option schemas, per-emulator adapters, supported scopes, validation, version migration, and safe fallbacks |
| Emulator settings inheritance | Define sparse profile storage, global/console/game/session precedence, scope prompts, reset behavior, and profile backup |
| Emulator selection UX | Define compatibility metadata, recommended choice criteria, console defaults, per-game overrides, and migration warnings for save states |
| RetroArch expert settings | Define native menu/config lifecycle, separate config layer, backup/restore, global visibility toggle, and protected OS-owned bindings |
| In-game audio mixer | Define stream isolation/tagging, master/stream gain order, per-game Game Volume persistence, temporary Music Volume override, and game-session teardown reset behavior |
| Local database | Select embedded DB, migration/versioning, FTS implementation |
| Activity History | Define event/summary retention model, per-item aggregation, deduplication, stable identity, and progress snapshot rules |
| Artwork cache | Define cache path, quota, eviction, user asset protection |
| Web API | Define API framework, versioning, WebSocket and auth implementation |
| Dashboard TLS | Define local certificate/trust flow and secure LAN pairing |
| File transfer | Define resumable upload protocol, chunk size, hash verification |
| Network filesystem | Select supported SMB/FTP/SFTP/WebDAV/NFS implementations |
| Metadata providers | Validate current API access, quotas, licensing and attribution for each provider |
| RetroAchievements | Validate emulator/core integration and credential handling |
| Dual-screen model | Define display roles, app layout contract, and input routing |
| Resource budgets | Establish target RAM/CPU/storage budgets per supported device |
| Cloud sync | Decide whether it is out of initial release and define future compatibility constraints |

No implementation team should invent product behavior for unresolved items. If a decision affects UX or data integrity, it must be documented in an ADR and reviewed before coding.

---

# 33. Reference: Existing Banana Player Feature Specification

The expanded OS requirements should be reconciled with the current Banana Player feature specification rather than replacing established behavior without review:

- Repository: https://github.com/tonywei92/banana-player
- Current feature document: https://github.com/tonywei92/banana-player/blob/main/FEATURES.md
- Existing Web Dashboard section: https://github.com/tonywei92/banana-player/blob/main/FEATURES.md#web-dashboard

The existing document contains detailed interaction rules for Home/Continue/Recent, music library organization, playlists, photo navigation, dual-screen behavior, web pairing, file upload/management, browser playback, target switching, and device volume. Those behaviors should be migrated into the OS requirements and regression-tested where they remain applicable.

**This specification expands the product scope. It does not authorize removing existing Banana Player behavior without an explicit migration decision.**
