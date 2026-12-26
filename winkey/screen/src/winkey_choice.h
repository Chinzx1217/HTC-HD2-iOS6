/* What the page Settings > HTC HD2 > Windows Key writes into org.htcleo.hd2settings, read by winkey.c at each press. */
#ifndef LEO_WINKEY_CHOICE_H
#define LEO_WINKEY_CHOICE_H
/* numbers in WinShort (a press) and WinLong (press and hold). Not in the file, or out of range = WIN_NONE.
 * The numbers are in people's settings files: only add at the end */
enum { WIN_NONE, WIN_SCREENSHOT, WIN_FLASHLIGHT, WIN_MUTE, WIN_LOCK, WIN_MEMOS, WIN_CAMERA, WIN_APP, WIN_VOICE_CONTROL,
       WIN_WAKE, WIN_SCREEN, WIN_END };
/* WIN_LOCK = "Turn Screen Off", WIN_WAKE = "Wake Screen", WIN_SCREEN = both. Notify name: state 1 = this library knows them */
#define SCREEN_NOTIFY "org.htcleo.hd2settings.winscreen"
/* WinShortApp and WinLongApp: the bundle identifier for WIN_APP, "" = none chosen */
#define WIN_MEMOS_ID "com.apple.VoiceMemos"
#define WIN_CAMERA_ID "com.apple.camera"
/* "Voice Control": hold Home for it. true or false, not in the file = true. homevoice.c in SpringBoard */
#define VOICE_KEY "HomeVoice"
/* notify name: state 1 = SpringBoard can do it (switch, and WIN_VOICE_CONTROL); posted by the page after a change */
#define VOICE_NOTIFY "org.htcleo.hd2settings.homevoice"
#endif
