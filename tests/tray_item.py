#!/usr/bin/env python3
# A test tray app (StatusNotifierItem + com.canonical.dbusmenu), for
# tests/tray.sh: registers with the watcher, answers GetLayout with a small
# menu, and writes what it was asked to do to the file in argv[1].
import sys
import gi
gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib

LOG = sys.argv[1]

ITEM_XML = """<node><interface name="org.kde.StatusNotifierItem">
<method name="Activate"><arg type="i" direction="in"/><arg type="i" direction="in"/></method>
<method name="SecondaryActivate"><arg type="i" direction="in"/><arg type="i" direction="in"/></method>
<property name="Title" type="s" access="read"/>
<property name="IconName" type="s" access="read"/>
<property name="Status" type="s" access="read"/>
<property name="Menu" type="o" access="read"/>
</interface></node>"""

MENU_XML = """<node><interface name="com.canonical.dbusmenu">
<method name="GetLayout"><arg type="i" direction="in"/><arg type="i" direction="in"/><arg type="as" direction="in"/>
<arg type="u" direction="out"/><arg type="(ia{sv}av)" direction="out"/></method>
<method name="AboutToShow"><arg type="i" direction="in"/><arg type="b" direction="out"/></method>
<method name="Event"><arg type="i" direction="in"/><arg type="s" direction="in"/><arg type="v" direction="in"/><arg type="u" direction="in"/></method>
</interface></node>"""


def log(s):
    with open(LOG, "a") as f:
        f.write(s + "\n")


def node(i, props, kids=()):
    return GLib.Variant("(ia{sv}av)", (i, props, [GLib.Variant("(ia{sv}av)", k) for k in kids]))


def layout():
    s = lambda v: GLib.Variant("s", v)
    kids = [
        (1, {"label": s("_Open window")}, []),
        (2, {"type": s("separator")}, []),
        (3, {"label": s("Mute"), "toggle-type": s("checkmark"), "toggle-state": GLib.Variant("i", 1)}, []),
        (4, {"label": s("Disabled"), "enabled": GLib.Variant("b", False)}, []),
        (5, {"label": s("Quit")}, []),
    ]
    return (1, (0, {"children-display": s("submenu")}, [GLib.Variant("(ia{sv}av)", k) for k in kids]))


def item_call(conn, sender, path, iface, method, params, inv):
    log("item %s" % method)
    inv.return_value(None)


def item_prop(conn, sender, path, iface, prop):
    return {"Title": GLib.Variant("s", "Test tray"), "IconName": GLib.Variant("s", "folder"),
            "Status": GLib.Variant("s", "Active"), "Menu": GLib.Variant("o", "/Menu")}[prop]


def menu_call(conn, sender, path, iface, method, params, inv):
    if method == "GetLayout":
        log("menu GetLayout")
        rev, root = layout()
        inv.return_value(GLib.Variant("(u(ia{sv}av))", (rev, root)))
    elif method == "AboutToShow":
        inv.return_value(GLib.Variant("(b)", (False,)))
    elif method == "Event":
        i, ev, _, _ = params.unpack()
        log("menu Event %d %s" % (i, ev))
        inv.return_value(None)


bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
bus.register_object("/StatusNotifierItem", Gio.DBusNodeInfo.new_for_xml(ITEM_XML).interfaces[0],
                    item_call, item_prop, None)
bus.register_object("/Menu", Gio.DBusNodeInfo.new_for_xml(MENU_XML).interfaces[0], menu_call, None, None)
bus.call_sync("org.kde.StatusNotifierWatcher", "/StatusNotifierWatcher", "org.kde.StatusNotifierWatcher",
              "RegisterStatusNotifierItem", GLib.Variant("(s)", ("/StatusNotifierItem",)), None,
              Gio.DBusCallFlags.NONE, 3000, None)
log("registered")
GLib.timeout_add_seconds(30, lambda: sys.exit(0))
GLib.MainLoop().run()
