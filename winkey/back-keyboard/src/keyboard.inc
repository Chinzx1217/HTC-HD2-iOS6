/* While typing, one press of the back key closes the on-screen keyboard and does nothing else.
 *
 * -[UIKeyboardImpl dismissKeyboard] is UIKit's own way (the hide key of the iPad's keyboard): it asks the first responder of
 * the key window to resign. In UIKit that takes over a waiting correction, turns an unfinished Chinese or Japanese word into plain
 * text (setDelegate:force: -> acceptAutocorrection, _unmarkText), and lets go of the views that an alert has pinned.
 * In a web page it is the same as "Done" above the keyboard (accessoryDone = resignFirstResponder).
 * All of it runs inside the app that owns the keyboard, in the same call as the back key always did: nobody is asked and
 * nothing waits.
 *
 * "Shown" = UIKit's keyboard is in a window and its host is on the screen. The wheels of a date or a list in the keyboard's place
 * are no keyboard. Anything missing, or nobody to resign: 0, the back key works as before. */
static int close_keyboard(void)
{
    id impl = (id)objc_getClass("UIKeyboardImpl"), host = (id)objc_getClass("UIPeripheralHost");

    impl = can(impl, "activeInstance") ? ID(impl, "activeInstance") : 0;
    host = impl && can(host, "sharedInstance") ? ID(host, "sharedInstance") : 0;
    if (!can(impl, "window") || !can(impl, "dismissKeyboard") || !can(impl, "delegateAsResponder") || !can(host, "isOnScreen"))
        return 0;
    if (!ID(impl, "window") || !YES_(host, "isOnScreen") || !ID(impl, "delegateAsResponder"))
        return 0;
    ((void (*)(id, SEL))objc_msgSend)(impl, SEL_("dismissKeyboard"));
    return 1;
}

