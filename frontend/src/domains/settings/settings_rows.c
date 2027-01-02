/* SPDX-License-Identifier: AGPL-3.0-only */
/* The settings rows: every category, heading, name, choice, help line, search
 * word and factory value in one table. Only text and numbers live here;
 * settings_data.c does the work and settings_prefs.c saves, both by id. To add
 * a row: an id in settings_priv.h, a line here, and a bind when it is saved. */
#include "domains/settings/settings_priv.h"
#include "core/set_index.h"
#include "core/side_switch.h"
#include "core/ui.h"

#include <stddef.h>

const char *const g_cat_names[SET_CAT_COUNT] = {
    "Look", "Sound", "Connections", "Games & apps", "Buttons", "Battery & sleep", "Lock & privacy", "Date & time", "System"
};

/* Choices. The order is the order shown; settings_prefs.c maps it to the saved
 * numbers where they differ. */
#define OPTS(name) static const set_opt_t name[]
OPTS(O_IFACE)   = {{"Classic UI", "Pictures and colours over your wallpaper"}, {"Console UI", "The new look, with dots"}};
OPTS(O_MODE)    = {{"Dark", "Black, best in the evening"}, {"Light", "Pale, best by day"}};
OPTS(O_TEXT)    = {{"Standard", "The most rows on a screen"}, {"Large", "A little bigger"}, {"Extra large", "The biggest, fewer rows on a screen"}};
OPTS(O_MOTION)  = {{"On", "Lists slide, sheets rise"}, {"Short", "Only quick fades"}, {"Off", "Nothing moves"}};
OPTS(O_BRIGHT)  = {{"Low", "Suits most rooms, uses the least battery"}, {"Medium", "Easier to see by day"}, {"High", "Uses the most battery"}};
OPTS(O_DARK)    = {{"Off", "Saves the most battery"}, {"Dim", "A faint glow"}, {"Stay on", "As bright as before"}};
OPTS(O_LOWBATT) = {{"No change", "Your colours stay"}, {"Red", "Also when the screen is off"}, {"Amber", "Also when the screen is off"},
                   {"Dim my colours", "Saves a little battery"}, {"Turn lights off", "Saves the most battery"}};
OPTS(O_BOOST)   = {{"Off", "100 is the loudest"}, {"Up to 125", "For quiet files"}, {"Up to 150", "Can distort on the speaker"}};
OPTS(O_CLICKS)  = {{"Off", "Silent menus"}, {"Soft", "Quiet and warm"}, {"Clear", "Easier to hear"}};
OPTS(O_RESUME)  = {{"Always", "Straight back to where you stopped"}, {"Ask me", "Asks first, so you can start fresh"}, {"Never", "Nothing is saved automatically"}};
OPTS(O_REPEAT)  = {{"Stop", "Silence after the last song"}, {"Start again", "From the first song"}, {"Repeat the song", "The same song over and over"}};
OPTS(O_VSTART)  = {{"Where you stopped", "Carries on with the same scene"}, {"At the beginning", "Every time"}};
OPTS(O_VDARK)   = {{"Pause", "The video waits for you"}, {"Keep the sound", "Like a radio, the screen stays dark"}};
OPTS(O_FONT)    = {{"Serif", "Letters with feet, like a printed book"}, {"Plain", "Clean letters, like the menus"}};
OPTS(O_BSIZE)   = {{"Small", "The most words on a page"}, {"Medium", "Comfortable for most"}, {"Large", "Easier on the eyes"}, {"Extra large", "The fewest words on a page"}};
OPTS(O_SORT)    = {{"Name", "A to z"}, {"Newest", "The last changed on top"}, {"Size", "The biggest on top"}};
OPTS(O_DSPEN)   = {{"SnapStylus\xE2\x84\xA2", "Follows the stick, springs to the middle"}, {"Mouse style", "Moves like a mouse, stays where you stop"}};
OPTS(O_CONFIRM) = {{"A right", "B goes back"}, {"B bottom", "A goes back"}};
OPTS(O_PORTS)   = {{"A right", "As it says on the buttons"}, {"A bottom", "What most ports were made for"}};
OPTS(O_HSHORT)  = {{"Recents", "In a game: switch game"}, {"Pause menu only", "In a game; nothing elsewhere"}, {"Nothing", "A press does nothing"}, {"Go home", "In a game: pause first, then home"}};
OPTS(O_HLONG)   = {{"App switcher", "Jump between your last apps"}, {"Control center", "Volume, Wi-Fi, lights and more"},
                   {"Screenshot", "Saves a picture of the screen"}, {"Nothing", "Holding does nothing"}};
OPTS(O_SIDE)    = {{"Silent", "No speaker, headphones keep playing"}, {"Lock buttons", "Every button but power is ignored"},
                   {"Do not disturb", "Messages stay quiet"}, {"Performance", "Full speed while it is on"},
                   {"Lights", "The lights follow the switch"}, {"Silent + lights off", "No speaker, no lights"}, {"Off", "The switch does nothing"}};
OPTS(O_SCROFF)  = {{"15 seconds", "Saves the most battery"}, {"30 seconds", "Good for most"}, {"1 minute", NULL}, {"2 minutes", NULL},
                   {"5 minutes", NULL}, {"Never", "Until you press power. Uses more battery"}};
OPTS(O_CPU)     = {{"Balanced", "Suits most games"}, {"Save battery", "Cooler and longer, but slower"}, {"Fastest", "For heavy games. Uses more battery"}};
OPTS(O_CLOCK)   = {{"14:05", "24 hours"}, {"2:05 pm", "AM and PM"}};
OPTS(O_LOOK)    = {{"Never", "Only when you check in updates"}, {"Once a day", "While Wi-Fi is on, never in a game"},
                   {"Once a day + download", "Downloads only on the charger"}};
_Static_assert(sizeof(O_SIDE) / sizeof(O_SIDE[0]) == SIDE_FN_COUNT, "Side switch choices");

#define PICK(o) KIND_CHOICE, o, (int)(sizeof(o) / sizeof((o)[0]))
#define SWITCH  KIND_TOGGLE, NULL, 0
#define LEVEL   KIND_LEVEL, NULL, 0
#define PAGE    KIND_PAGE, NULL, 0
#define INFO    KIND_INFO, NULL, 0

static setting_item_t g_rows[] = {
    {SID_WALLPAPER, CAT_LOOK, "Screen", "Wallpaper", "The picture behind home and the lock screen: one of ours, or a photo of yours.",
     "background picture photo image theme lock", PAGE, FAC_PAGE, 0},
    {SID_BRIGHTNESS, CAT_LOOK, NULL, "Brightness", "Below 50 % the picture itself gets darker, for the night.", "display backlight light dark dim", LEVEL, FAC_NONE, 0},
    {SID_INTERFACE, CAT_LOOK, NULL, "Interface", "How everything looks. You can switch back at any time.", "theme style look classic console dots dark new design", PICK(O_IFACE), FAC_NONE, 0},
    {SID_MODE, CAT_LOOK, NULL, "Mode", "The colours of every screen.", "dark light black white day night theme colours", PICK(O_MODE), 0, 0},
    {SID_TEXT_SIZE, CAT_LOOK, NULL, "Text size", "How big text and rows are. Larger sizes show fewer rows.", "font letters bigger smaller zoom eyes", PICK(O_TEXT), 0, 0},
    {SID_MOTION, CAT_LOOK, NULL, "Animations", "How lists, sheets and screens move.", "motion transitions reduced effects", PICK(O_MOTION), 0, 0},
    {SID_LIGHTS, CAT_LOOK, "Lights", "Light colours", "The lights around the left stick, on F1 and F2 and on the back.", "led leds rgb lights color colors template", PAGE, 0, 0},
    {SID_LIGHT_BRIGHT, CAT_LOOK, NULL, "Light brightness", "How bright the lights glow.", "led leds rgb", PICK(O_BRIGHT), 0, 0},
    {SID_LIGHT_SCREENOFF, CAT_LOOK, NULL, "Lights when the screen is off", "In sleep the lights are always off.", "led leds rgb dark", PICK(O_DARK), 0, 0},
    {SID_LIGHT_LOWBATT, CAT_LOOK, NULL, "Low battery light", "A warning at 10 % and below. Your colours come back when you charge.", "led leds rgb warning", PICK(O_LOWBATT), 1, 0},

    {SID_VOLUME, CAT_SOUND, NULL, "Volume", "One level for music, videos and games.", "master loud louder quiet mute audio", LEVEL, FAC_NONE, 0},
    {SID_BOOST, CAT_SOUND, NULL, "Louder than 100", "Lets the volume go past 100 for quiet files.", "volume boost limit audio", PICK(O_BOOST), 0, 0},
    {SID_UI_SOUNDS, CAT_SOUND, NULL, "Menu sounds", "When you move and choose. Never in games or videos.", "ui sounds clicks chimes beep audio", PICK(O_CLICKS), 1, 0},
    {SID_BG_MUSIC, CAT_SOUND, "While playing", "Music keeps playing in games", "Off: your music pauses when a game starts.", "background music song", SWITCH, 1, 0},
    {SID_GAME_VOL, CAT_SOUND, NULL, "Game sound level", "Lower it to hear your music over the game.", "game audio mix mixer volume", LEVEL, 100, 0},

    {SID_WIFI, CAT_NET, NULL, "Wi-Fi", "Join a network. PocketOS remembers it and reconnects automatically.", "wifi internet network ssid wlan password online connectivity", PAGE, FAC_NONE, 0},
    {SID_BT, CAT_NET, NULL, "Bluetooth", "Headphones, speakers and gamepads. Paired ones reconnect automatically.", "headphones earbuds speaker gamepad joy-con pair wireless connectivity", PAGE, FAC_NONE, 0},
    {SID_ADDRESS, CAT_NET, NULL, "Device address", "What a phone or computer on the same Wi-Fi uses to reach this handheld.", "ip address companion network", INFO, FAC_NONE, 0},
    {SID_SSH, CAT_NET, "For computers", "Remote login (SSH)", "For computers on the same Wi-Fi. Leave it off if you're not sure.", "ssh developer debugging terminal shell", SWITCH, 0, 0},
    {SID_SSH_USER, CAT_NET, NULL, "Login user name", "Type this name when the computer asks who you are. It is the same on every PocketOS.", "ssh root user name", INFO, FAC_NONE, 0},
    {SID_SSH_PASS, CAT_NET, NULL, "Login password", "For both kinds of remote login. Made for this handheld; you can choose your own.", "ssh root password change", PAGE, FAC_NONE, 0},
    {SID_USB, CAT_NET, NULL, "Remote login over USB", "For computers on the USB-C cable, without Wi-Fi.", "usb debugging ssh cable developer", PAGE, FAC_PAGE, 0},

    {SID_RESUME, CAT_APPS, "Games", "Carry on where you left off", "Leaving a game saves your spot, and opening it again puts you back there.", "quick resume auto save state continue", PICK(O_RESUME), 0, 0},
    {SID_REWIND, CAT_APPS, NULL, "Rewind", "Menu (or your shortcut button) + left in a game shows the last minutes. For NES, SNES, Mega Drive, Game Boy and GBA.", "back undo time", SWITCH, 1, 0},
    {SID_GAME_ART, CAT_APPS, NULL, "Covers", "Covers, names, years and genres for your games, from the internet.", "scraper scrape box game art details pictures metadata", PAGE, FAC_NONE, 0},
    {SID_ACHV, CAT_APPS, NULL, "RetroAchievements", "Trophies for your games, with your free account at retroachievements.org.", "achievements trophies cheevos ra account sign in login points", PAGE, FAC_NONE, 0},
    {SID_REPEAT, CAT_APPS, "Music and video", "When a playlist ends", "Also changes in the music player.", "repeat mode loop", PICK(O_REPEAT), 0, 0},
    {SID_VIDEO_START, CAT_APPS, NULL, "Videos start", "Where a video begins when you open it again.", "video resume restart continue movie", PICK(O_VSTART), 0, 0},
    {SID_VIDEO_OFF, CAT_APPS, NULL, "Video when the screen goes off", "What a playing video does when you turn the screen off.", "movie audio background", PICK(O_VDARK), 0, 0},
    {SID_BOOK_FONT, CAT_APPS, "Books", "Book font", "The letters in the reader.", "serif reader font typeface ebook", PICK(O_FONT), 0, 0},
    {SID_BOOK_SIZE, CAT_APPS, NULL, "Book text size", "Y changes it while you read.", "reader font size ebook letters", PICK(O_BSIZE), 1, 0},
    {SID_SORT, CAT_APPS, "Files", "Sort files by", "Folders always come first.", "file sort order storage", PICK(O_SORT), 0, 0},
    {SID_HIDDEN, CAT_APPS, NULL, "Show hidden folders", "Folders that start with a dot, and folders with a file named .hidden in them.", "dot files storage", SWITCH, 0, 0},

    {SID_CHECK, CAT_BUTTONS, NULL, "Check the controls", "Every button, both sticks, the lights and the buzz.", "controller test tester buttons broken stuck gamepad joystick vibration rumble lights leds", PAGE, FAC_NONE, 0},
    {SID_SWAP_AB, CAT_BUTTONS, NULL, "Confirm with", "In PocketOS only. Games keep their own buttons.", "swap a b nintendo xbox layout controls back", PICK(O_CONFIRM), 0, 0},
    {SID_REMAP, CAT_BUTTONS, NULL, "Button mapping", "What each button does everywhere, also in games. Menu, the d-pad and volume keep their job.", "remap swap a b layout controls", PAGE, FAC_PAGE, 0},
    {SID_HOTKEYS, CAT_BUTTONS, NULL, "Shortcuts", "Two buttons at once: quit a port, brightness, play and pause.", "hotkeys combo keys controls", PAGE, FAC_PAGE, 0},
    {SID_PORT_BUTTONS, CAT_BUTTONS, NULL, "A and B in ports", "For games from PortMaster. Counts from the next port you start.", "port buttons xbox swap portmaster", PICK(O_PORTS), 0, 0},
    {SID_HOME_SHORT, CAT_BUTTONS, "Home button", "Short press", "What a short press of the home button does.", "home button", PICK(O_HSHORT), 0, 0},
    {SID_HOME_LONG, CAT_BUTTONS, NULL, "Hold", "What holding the home button for a moment does.", "home button hold long press switcher", PICK(O_HLONG), 0, 0},
    {SID_SIDE_FN, CAT_BUTTONS, "Side switch", "What it does", "What the side switch does when it is on.", "side switch silent mute lock fn slide", PICK(O_SIDE), 0, 0},
    {SID_SIDE_INVERT, CAT_BUTTONS, NULL, "Swap its on and off", "If the switch reads on in the position you think of as off.", "side switch direction flip", SWITCH, 0, 0},
    {SID_STICKS, CAT_BUTTONS, "Sticks", "Calibrate sticks", "Fixes drift: a stick that moves on its own or does not reach the edge.", "joystick analog deadzone drift controls", PAGE, FAC_PAGE, 0},
    {SID_DS_PEN, CAT_BUTTONS, NULL, "Pen in Nintendo DS games", "How the right stick moves the pen on the lower screen.", "nintendo ds touch screen snapstylus snap stylus mouse pointer cursor analog stick", PICK(O_DSPEN), 0, 0},

    {SID_SCREEN_OFF, CAT_POWER, NULL, "Screen goes off after", "When you press nothing. Music keeps playing. To sleep, hold power.", "screen timeout display dark power sleep suspend standby", PICK(O_SCROFF), 1, 0},
    {SID_CPU, CAT_POWER, NULL, "Speed", "Save battery runs cooler, fastest is for heavy games.", "cpu profile performance turbo powersave fast slow heat", PICK(O_CPU), 0, 0},
    {SID_WIFI_PS, CAT_POWER, NULL, "Wi-Fi rests when the screen is off", "Saves battery. Stays awake for downloads, the companion and remote login.", "wifi power saving", SWITCH, 1, 0},

    {SID_LOCK, CAT_LOCK, NULL, "Lock when the screen goes off", "The back button unlocks. The power button always locks.", "lock screen", SWITCH, 1, 0},
    {SID_PASSCODE, CAT_LOCK, NULL, "Passcode", "4 d-pad presses. Forgot it? Delete the passcode line in .pocketos/settings.conf on the card.", "pin password code unlock security", PAGE, FAC_NONE, 0},
    {SID_INCOGNITO, CAT_LOCK, NULL, "Incognito", "Nothing you open or search for is remembered. Off again after a restart.", "private history secret", SWITCH, FAC_NONE, 0},
    {SID_CLEAR_HISTORY, CAT_LOCK, NULL, "Clear history", "Empties recent activity, searches and play times. Your files, saves and places in books stay.", "delete recent activity private", PAGE, FAC_NONE, 0},

    {SID_TIME_AUTO, CAT_TIME, NULL, "Set automatically", "Uses Wi-Fi. Off: you set the date and time yourself.", "automatically ntp sync internet clock", SWITCH, 1, 0},
    {SID_TIME_SYNC, CAT_TIME, NULL, "Set it now", "Asks the internet for the time right now.", "sync ntp clock", PAGE, FAC_NONE, 0},
    {SID_DATE_TIME, CAT_TIME, NULL, "Date and time", "First the date, then the time. Turns off \"Set automatically\".", "clock day month year hour minute", PAGE, FAC_NONE, 0},
    {SID_TZ, CAT_TIME, NULL, "Time zone", "Where you are. The clock, recent activity and games all use it.", "city country utc gmt clock", PAGE, FAC_NONE, 0},
    {SID_CLOCK, CAT_TIME, NULL, "Clock", "How the time is written.", "24-hour 12-hour am pm format", PICK(O_CLOCK), 0, 0},

    {SID_UPDATES, CAT_SYSTEM, NULL, "Updates", "Looks for a newer PocketOS over Wi-Fi. The system you run now is kept.", "upgrade new version software firmware", PAGE, FAC_NONE, 0},
    {SID_AUTO_UPDATE, CAT_SYSTEM, NULL, "Look for updates", "Installing always waits for you.", "automatic updates upgrade check download", PICK(O_LOOK), 1, 0},
    {SID_STORAGE, CAT_SYSTEM, NULL, "Storage", "What fills the card, and how much is free.", "space sd card full memory", PAGE, FAC_NONE, 0},
    {SID_BACKUP, CAT_SYSTEM, NULL, "Backup and restore", "Settings, playlists and saves in one file on the card, and back.", "export import copy saves", PAGE, FAC_NONE, 0},
    {SID_PREVIOUS, CAT_SYSTEM, NULL, "Go back to the version before", "Undoes the last update. Games, saves and settings stay.", "previous system rollback slot downgrade", PAGE, FAC_NONE, 0},
    {SID_ABOUT, CAT_SYSTEM, NULL, "About", "The version, this handheld and the licences.", "version info licence license build", PAGE, FAC_NONE, 0},
    {SID_RESET, CAT_SYSTEM, NULL, "Reset settings", "Back to how PocketOS came. Games, saves and media stay.", "factory erase wipe default", PAGE, FAC_NONE, 0},
};
#define NROWS ((int)(sizeof(g_rows) / sizeof(g_rows[0])))

int set_row_count(void) { return NROWS; }
setting_item_t *set_row_at(int i) { return i >= 0 && i < NROWS ? &g_rows[i] : NULL; }

setting_item_t *set_row(set_id_t id) {
    for (int i = 0; i < NROWS; ++i) if (g_rows[i].id == id) return &g_rows[i];
    return NULL;
}

/* Dark or light is a choice of the new look only: Classic UI has one set of colours. */
int set_row_shown(const setting_item_t *it) { return it->id != SID_MODE || ui_dots(); }

int set_cat_rows(int cat) {
    int n = 0;
    for (int i = 0; i < NROWS; ++i) n += (g_rows[i].cat == cat && set_row_shown(&g_rows[i]));
    return n;
}

setting_item_t *set_cat_item(int cat, int n) {
    for (int i = 0; i < NROWS; ++i) if (g_rows[i].cat == cat && set_row_shown(&g_rows[i]) && n-- == 0) return &g_rows[i];
    return NULL;
}

int set_row_place(const setting_item_t *it) {
    int n = 0;
    for (const setting_item_t *p = g_rows; p < it; ++p) n += (p->cat == it->cat && set_row_shown(p));
    return n;
}

void set_rows_publish(void) {
    static set_index_row_t ix[NROWS];
    int n = 0;
    for (int i = 0; i < NROWS; ++i) {
        const setting_item_t *it = &g_rows[i];
        if (set_row_shown(it)) ix[n++] = (set_index_row_t){it->id, it->label, g_cat_names[it->cat], it->words, it->help};
    }
    set_index_publish(ix, n);
}
