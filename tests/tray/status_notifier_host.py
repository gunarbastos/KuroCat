#!/usr/bin/env python3
"""Private StatusNotifier host used for KuroCat's Linux tray integration test.

It owns the watcher name on an isolated D-Bus session, imports the application's
exported DBusMenu, injects a real X11 button-3 click, and screenshots the virtual
display while the menu is mapped.
"""

import ctypes
import os
import subprocess
import sys

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("DbusmenuGtk3", "0.4")
from gi.repository import DbusmenuGtk3, Gdk, Gio, GLib, Gtk

Gdk.set_allowed_backends("x11")


WATCHER_XML = """
<node>
  <interface name="org.kde.StatusNotifierWatcher">
    <method name="RegisterStatusNotifierItem">
      <arg name="service" type="s" direction="in"/>
    </method>
    <method name="RegisterStatusNotifierHost">
      <arg name="service" type="s" direction="in"/>
    </method>
    <property name="RegisteredStatusNotifierItems" type="as" access="read"/>
    <property name="IsStatusNotifierHostRegistered" type="b" access="read"/>
    <property name="ProtocolVersion" type="i" access="read"/>
    <signal name="StatusNotifierItemRegistered"><arg type="s"/></signal>
    <signal name="StatusNotifierItemUnregistered"><arg type="s"/></signal>
    <signal name="StatusNotifierHostRegistered"/>
  </interface>
</node>
"""


class PrivateTrayHost:
    def __init__(self):
        self.connection = None
        self.registered = []
        self.remote_menu = None
        self.clicked = False
        self.success = False
        self.screenshot_path = os.environ.get(
            "KUROCAT_TRAY_SCREENSHOT", "/tmp/kurocat-tray-headless.png"
        )

        self.window = Gtk.Window(title="KuroCat private tray test")
        self.window.set_default_size(620, 130)
        self.window.set_keep_above(True)
        self.window.connect("destroy", Gtk.main_quit)

        box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=18)
        box.set_border_width(22)
        self.window.add(box)
        icon_path = os.environ.get("KUROCAT_TRAY_ICON")
        self.button = Gtk.Button()
        if icon_path and os.path.exists(icon_path):
            self.button.set_image(Gtk.Image.new_from_file(icon_path))
        self.button.set_tooltip_text("KuroCat native StatusNotifier item")
        self.button.connect("button-press-event", self.on_button_press)
        box.pack_start(self.button, False, False, 0)
        self.label = Gtk.Label(label="Waiting for KuroCat StatusNotifierItem…")
        self.label.set_xalign(0.0)
        box.pack_start(self.label, True, True, 0)
        self.window.show_all()
        self.window.move(40, 40)

        node = Gio.DBusNodeInfo.new_for_xml(WATCHER_XML)
        self.interface_info = node.interfaces[0]
        Gio.bus_own_name(
            Gio.BusType.SESSION,
            "org.kde.StatusNotifierWatcher",
            Gio.BusNameOwnerFlags.NONE,
            self.on_bus_acquired,
            self.on_name_acquired,
            self.on_name_lost,
        )
        GLib.timeout_add_seconds(12, self.fail_timeout)

    def on_bus_acquired(self, connection, _name):
        self.connection = connection
        connection.register_object(
            "/StatusNotifierWatcher",
            self.interface_info,
            self.on_method_call,
            self.on_get_property,
            None,
        )

    def on_name_acquired(self, _connection, _name):
        print("WATCHER_READY", flush=True)

    def on_name_lost(self, _connection, _name):
        print("FAIL: could not own org.kde.StatusNotifierWatcher", flush=True)
        Gtk.main_quit()

    def on_get_property(self, _connection, _sender, _path, _interface, prop):
        if prop == "RegisteredStatusNotifierItems":
            return GLib.Variant("as", self.registered)
        if prop == "IsStatusNotifierHostRegistered":
            return GLib.Variant("b", True)
        if prop == "ProtocolVersion":
            return GLib.Variant("i", 0)
        return None

    def on_method_call(
        self, connection, sender, _path, _interface, method, parameters, invocation
    ):
        service = parameters.unpack()[0]
        if method == "RegisterStatusNotifierHost":
            invocation.return_value(None)
            return
        if method != "RegisterStatusNotifierItem":
            invocation.return_dbus_error("org.kde.StatusNotifier.Error", "Unknown method")
            return

        if service.startswith("/"):
            bus_name, item_path = sender, service
        else:
            bus_name, item_path = service, "/StatusNotifierItem"
        identity = f"{bus_name}{item_path}"
        self.registered.append(identity)
        connection.emit_signal(
            None,
            "/StatusNotifierWatcher",
            "org.kde.StatusNotifierWatcher",
            "StatusNotifierItemRegistered",
            GLib.Variant("(s)", (identity,)),
        )
        invocation.return_value(None)
        print(f"ITEM_REGISTERED bus={bus_name} path={item_path}", flush=True)
        GLib.idle_add(self.attach_item, bus_name, item_path)

    def attach_item(self, bus_name, item_path):
        try:
            proxy = Gio.DBusProxy.new_sync(
                self.connection,
                Gio.DBusProxyFlags.NONE,
                None,
                bus_name,
                item_path,
                "org.kde.StatusNotifierItem",
                None,
            )
            menu_value = proxy.get_cached_property("Menu")
            if menu_value is None:
                raise RuntimeError("StatusNotifierItem has no Menu property")
            menu_path = menu_value.unpack()
            self.remote_menu = DbusmenuGtk3.Menu.new(bus_name, menu_path)
            self.label.set_text(
                f"Native item: {item_path}\nExported menu: {menu_path}\n"
                "Automated input: XTest button 3"
            )
            print(f"MENU_EXPORTED path={menu_path}", flush=True)
            GLib.timeout_add(100, self.wait_for_menu)
        except Exception as exc:
            print(f"FAIL: {exc}", flush=True)
            Gtk.main_quit()
        return GLib.SOURCE_REMOVE

    def menu_labels(self):
        labels = []
        if not self.remote_menu:
            return labels
        for child in self.remote_menu.get_children():
            if isinstance(child, Gtk.MenuItem):
                labels.append(child.get_label() or "")
        return labels

    def wait_for_menu(self):
        labels = self.menu_labels()
        if len(labels) < 8:
            return GLib.SOURCE_CONTINUE
        required = (("Settings", "设置"), ("Quit KuroCat", "退出 KuroCat"))
        if not all(
            any(any(needle in label for needle in alternatives) for label in labels)
            for alternatives in required
        ):
            print(f"FAIL: required commands missing: {labels}", flush=True)
            Gtk.main_quit()
            return GLib.SOURCE_REMOVE
        print(f"MENU_READY items={len(labels)} labels={labels}", flush=True)
        GLib.timeout_add(150, self.inject_right_click)
        return GLib.SOURCE_REMOVE

    def inject_right_click(self):
        self.window.present()
        if self.window.get_window() is not None:
            self.window.get_window().raise_()
        while Gtk.events_pending():
            Gtk.main_iteration_do(False)
        window = self.button.get_window()
        if window is None:
            print("FAIL: tray button has no GdkWindow", flush=True)
            Gtk.main_quit()
            return GLib.SOURCE_REMOVE
        origin = window.get_origin()
        allocation = self.button.get_allocation()
        x = int(origin[1] + allocation.x + allocation.width / 2)
        y = int(origin[2] + allocation.y + allocation.height / 2)

        x11 = ctypes.CDLL("libX11.so.6")
        xtst = ctypes.CDLL("libXtst.so.6")
        x11.XOpenDisplay.restype = ctypes.c_void_p
        x11.XFlush.argtypes = [ctypes.c_void_p]
        x11.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
        x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
        xtst.XTestFakeMotionEvent.argtypes = [
            ctypes.c_void_p,
            ctypes.c_int,
            ctypes.c_int,
            ctypes.c_int,
            ctypes.c_ulong,
        ]
        xtst.XTestFakeButtonEvent.argtypes = [
            ctypes.c_void_p,
            ctypes.c_uint,
            ctypes.c_int,
            ctypes.c_ulong,
        ]
        xtst.XTestFakeMotionEvent.restype = ctypes.c_int
        xtst.XTestFakeButtonEvent.restype = ctypes.c_int
        display = x11.XOpenDisplay(None)
        if not display:
            print("FAIL: XOpenDisplay returned null", flush=True)
            Gtk.main_quit()
            return GLib.SOURCE_REMOVE
        moved = xtst.XTestFakeMotionEvent(display, -1, x, y, 0)
        pressed = xtst.XTestFakeButtonEvent(display, 3, True, 0)
        released = xtst.XTestFakeButtonEvent(display, 3, False, 0)
        x11.XSync(display, 0)
        x11.XCloseDisplay(display)
        print(
            f"XTEST target=({x},{y}) origin={origin} allocation={allocation} "
            f"moved={moved} pressed={pressed} released={released}",
            flush=True,
        )
        GLib.timeout_add(600, self.capture)
        return GLib.SOURCE_REMOVE

    def on_button_press(self, _widget, event):
        print(f"HOST_EVENT button={event.button} time={event.time}", flush=True)
        if event.button == 3 and self.remote_menu:
            self.clicked = True
            self.remote_menu.popup_at_pointer(event)
            return True
        return False

    def capture(self):
        captured = subprocess.run(
            ["import", "-window", "root", self.screenshot_path],
            check=False,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        if captured.returncode != 0:
            print(f"FAIL: could not capture virtual display: {captured.stderr.strip()}", flush=True)
            Gtk.main_quit()
            return GLib.SOURCE_REMOVE
        visible = bool(self.remote_menu and self.remote_menu.get_mapped())
        print(
            f"SCREENSHOT path={self.screenshot_path} menu_mapped={visible} clicked={self.clicked}",
            flush=True,
        )
        if self.clicked and visible:
            self.success = True
            print("PASS: native tray right-click opened exported KuroCat menu", flush=True)
        else:
            print("FAIL: menu was not mapped after right-click", flush=True)
        Gtk.main_quit()
        return GLib.SOURCE_REMOVE

    def fail_timeout(self):
        print("FAIL: timed out waiting for native tray menu", flush=True)
        Gtk.main_quit()
        return GLib.SOURCE_REMOVE


if __name__ == "__main__":
    host = PrivateTrayHost()
    Gtk.main()
    sys.exit(0 if host.success else 1)
