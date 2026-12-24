/* What the page Settings > HTC HD2 > Windows Key writes into org.htcleo.hd2settings, read by winkey.c at each press. */
#ifndef LEO_WINKEY_CHOICE_H
#define LEO_WINKEY_CHOICE_H
/* numbers in WinShort (a press) and WinLong (press and hold). Not in the file, or out of range = WIN_NONE.
 * The numbers are in people's settings files: only add at the end */
enum { WIN_NONE, WIN_SCREENSHOT, WIN_FLASHLIGHT, WIN_MUTE, WIN_LOCK, WIN_MEMOS, WIN_CAMERA, WIN_APP, WIN_END };
/* WinShortApp and WinLongApp: the bundle identifier for WIN_APP, "" = none chosen */
#define WIN_MEMOS_ID "com.apple.VoiceMemos"
#define WIN_CAMERA_ID "com.apple.camera"
#endif
