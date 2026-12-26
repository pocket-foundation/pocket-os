# PocketOS Frontend UI Design Specification (TrimUI Brick Pro)

## 1. Design Goals
- **Built for 3.95" 1024×768 (4:3, 324 PPI):** High-contrast, generous typography and spacing so every label is effortless to read at handheld distance.
- **Instant Boot & Resume:** Cold boot directly into the launcher in seconds; 1-button resume of the last played game.
- **Dual-Analog First:** Designed around the Brick Pro's **two Hall-effect sticks + L3/R3** and **FN slide switch**, not just a D-pad.
- **PC-First Development:** Native C/C++ (SDL2 + OpenGL ES 2.0 / SDL2_ttf / SDL2_image) that runs in a 1024×768 desktop window on Linux for fast iteration, and cross-compiles identically for Allwinner A133P.

---

## 2. Visual System & Layout Grid (1024×768)

### 3-Zone Screen Layout
```text
+------------------------------------------------------------------+
|  [Recents]  Consoles  Favorites  Tools  Settings   WiFi  87% 13:45|  64px  Top Bar
+------------------------------------------------------------------+
|                                                                  |
|   Main Content Area (1024 x 632, 28px outer padding)             |  632px Content
|                                                                  |
+------------------------------------------------------------------+
|  (A) Launch   (B) Back   (X) Favorite   (L1/R1) Tabs   (R3) View |  72px  Hint Bar
+------------------------------------------------------------------+
```

### Color Palette (Dark Matte Default Theme)
| Token | Hex | Usage |
| :--- | :--- | :--- |
| `bg_primary` | `#0F1115` | Main canvas background |
| `bg_surface` | `#181C23` | Cards, panels, settings rows |
| `bg_elevated` | `#232934` | Focused item / active pill |
| `accent` | `#3B82F6` (or customizable) | Active focus ring, sliders, progress |
| `text_primary` | `#F3F4F6` | Titles, focused labels |
| `text_secondary` | `#9CA3AF` | Metadata, hints, inactive tabs |
| `status_ok` | `#22C55E` | Battery charging, Wi-Fi connected |
| `status_warn` | `#F59E0B` | Low battery (< 20%) |

### Typography (Crisp Sans-Serif, e.g. Inter / Noto Sans)
- **Screen / Hero Title:** `34px` Bold
- **List Item / Tab:** `24px` Medium (row height `56px`, 9–10 visible items)
- **Metadata / Hints:** `18px` Regular
- **Monospace (Clock / FPS / Calibration):** `18px` Mono

---

## 3. Dual-Analog & Hardware Control Scheme

| Control | Function in Frontend |
| :--- | :--- |
| **D-Pad / Left Stick** | Primary navigation (up/down/left/right) |
| **Right Stick (Up/Down)** | Smooth scroll game description / fast-scrub long ROM lists |
| **L1 / R1** | Switch top-level tabs (`Recents` · `Consoles` · `Favorites` · `Tools` · `Settings`) |
| **L2 / R2** | Jump page up / page down in game lists |
| **A (`BTN_EAST`)** | Confirm / Launch game |
| **B (`BTN_SOUTH`)** | Back / Cancel |
| **X (`BTN_NORTH`)** | Toggle Favorite |
| **Y (`BTN_WEST`)** | Game options (choose core, reset save, box art) |
| **L3 / R3** | **L3:** Quick Search · **R3:** Toggle List vs. Box-Art Grid view |
| **Menu (`BTN_MODE`)** | Open In-Game Quick Overlay (when in emulator) |
| **FN Slide Switch** | Configurable hardware shortcut (e.g., Mute / RGB Off / Performance mode) |

---

## 4. Core Screens

### 4.1 Recents (Default Home)
- **Left (60%):** Hero card of the last-played game (screenshot/box art, game title, system badge, play time, *"Press A to Resume"*).
- **Right (40%):** Vertical list of the next 5 recently played titles.

### 4.2 Consoles & Game Browser
- **Consoles View:** Clean 3-column × 2-row card grid (each card shows console icon, name, game count).
- **Game List View (Split 4:3):**
  - Left `560px`: Clean scrollable title list with active focus pill.
  - Right `408px`: Box art (max `360×360`, aspect-preserved) + system/core badge + play time.
- **Grid View (R3 toggle):** 4-column box-art gallery for visual browsing.

### 4.3 In-Game Quick Overlay (`Menu` Button)
- Translucent dark modal (`#0F1115` @ 88% opacity) over paused gameplay:
  - **Resume Game**
  - **Save State / Load State** (slot selector with screenshot thumbnail)
  - **Quick Sliders:** Brightness & Volume
  - **Controls:** D-Pad ↔ Left Stick swap toggle
  - **Quit to PocketOS**

### 4.4 Hardware-Aware Settings (Brick Pro Specific)
1. **Dual Analog Stick Calibration:** Live side-by-side 2D crosshair visualizers for **Left Stick (`0x29`)** and **Right Stick (`0x28`)**, showing raw vs. scaled coordinates, center recalibration button, and circular deadzone slider.
2. **RGB LED Control:** Color/mode picker + brightness (handling Brick Pro's swapped L/R RGB channels transparently).
3. **Display & Power:** Backlight, color temperature (`/sys/class/disp/disp/attr/color_temperature`), idle sleep timer, CPU governor (`ondemand` / `performance`).
4. **Network & USB:** Wi-Fi scanner (`wlan0` / `wpa_supplicant`), SSH status, USB-C gadget mode (MTP / ADB).

---

## 5. C/C++ Implementation Architecture (`frontend/`)
- **Loop:** Single-threaded 60 Hz SDL2 event + render loop (minimal RAM, ~15–25 MB footprint).
- **Modules:**
  - `src/app.c` — State machine (`HOME`, `CONSOLES`, `GAMES`, `SETTINGS`, `CALIBRATION`, `OVERLAY`)
  - `src/render.c` — SDL2 / GLES2 rounded-rect, texture cache (LRU for box art), TTF text cache
  - `src/input.c` — Reads `PocketOS-Gamepad` via SDL2 GameController API (and keyboard arrow/Enter/Esc fallback on PC)
  - `src/library.c` — Fast ROM scanner & SQLite/JSON metadata + recents store
  - `src/sys.c` — Sysfs helpers (AXP2202 battery, backlight, Wi-Fi, `pocket-inputd` calibration config)
