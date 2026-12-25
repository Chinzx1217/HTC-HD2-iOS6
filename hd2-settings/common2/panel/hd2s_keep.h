/* What is switched on stays on, also after a restart or a crash: 1. Off again after every start: 0.
 * 0 until the owner has seen it work on the phone; main changes it. The page AND the program that puts the setting back
 * (leo-wifi-dhcp for the flicker switch) have to be built with the same value.
 * There is none for the phone radio on purpose: only a tap turns it on. */
#ifndef HD2S_KEEP_H
#define HD2S_KEEP_H
#define HD2S_KEEP_FLICKER 0
#define HD2S_KEEP_CAMERA 0
#endif
