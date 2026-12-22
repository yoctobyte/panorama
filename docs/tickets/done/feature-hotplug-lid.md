# Monitor hotplug, lid and suspend

Created: 2026-12-04
Ideas: 112
Blocked-by: -
Owner: -
Summary: A screen unplugged: its windows go to another and come back when it returns (by output name); lid closed with an external screen: the internal one turns off, without one: suspend (logind decides; Panorama keeps no inhibitor); before suspend the lock (if lock_on_suspend), after resume a full redraw and the outputs checked again.

## Log
- 2026-12-04 filed from IDEAS 112
- 2026-12-05 built. Screens by name (shell.c): a screen that goes keeps its layout settings, its windows remember it (win->home, their size) and come back when a screen of that name returns; a window the user moved elsewhere stays. Lid (main.c, libinput switch): closed with another screen on, the laptop's own (eDP/LVDS/DSI) goes off and its windows move; open, back; the other screen unplugged while the lid is closed: the laptop's own on again. Without another screen logind suspends as before (no lid inhibitor). Suspend (panorama-bus, system bus): logind PrepareForSleep; a delay inhibitor (released on the compositor's sleep-ok or after 2 s) so the lock (new setting lock_on_suspend, default yes, needs a locker) is up before sleep; after resume every screen redrawn. Only a Panorama on DRM listens (nested and headless set PANORAMA_NO_LOGIND). Test hooks: PANORAMA_TEST_HOTPLUG (signal SIGRTMIN+1: the current screen unplugged and plugged again, same name), PANORAMA_TEST_LID (SIGRTMIN+2), PANORAMA_INTERNAL_OUTPUT; SIGUSR2 is MOD+U's update, found the hard way. tests/hotplug.sh 5 ok. Not tested: a real suspend (logind's signal) and a real lid; the owner can try on a laptop.
