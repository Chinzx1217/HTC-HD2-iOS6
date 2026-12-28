/* What plays, as SpringBoard has it. -[SBMediaController _nowPlayingInfo] gives nothing while its nowPlayingApplication and SpringBoard's nowPlayingApp are
 * not the same object. That is so with the player of this phone: the pause sign is there, the title is not (run of 29 Dec), although Apple's lock screen
 * has the title from the same call that fills _nowPlayingInfo. Then what stands in the two ivars is taken. Both are set and emptied together by
 * -[SpringBoard setNowPlayingInfo:forApplication:]. Main thread. */
#ifndef LEO_NOWPLAYING_H
#define LEO_NOWPLAYING_H
#include <objc/message.h>
#include <objc/runtime.h>

static id leo_held(id o, const char *name)
{
    Ivar v = o ? class_getInstanceVariable(object_getClass(o), name) : 0;
    const char *t = v ? ivar_getTypeEncoding(v) : 0;

    return t && *t == '@' ? object_getIvar(o, v) : 0;
}

/* the application whose values stand there now, or 0 */
static id leo_playing_app(void)
{
    return leo_held(((id (*)(id, SEL))objc_msgSend)((id)objc_getClass("UIApplication"), sel_registerName("sharedApplication")), "_nowPlayingApp");
}

/* media: SBMediaController, never 0 */
static id leo_playing_info(id media)
{
    id d = ((id (*)(id, SEL))objc_msgSend)(media, sel_registerName("_nowPlayingInfo"));

    return d ? d : leo_playing_app() ? leo_held(media, "_nowPlayingInfo") : 0;
}
#endif
