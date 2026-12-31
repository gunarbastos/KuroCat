// Exercise the real dialogs without starting input, audio, the updater or the pet.
#define main kurocat_application_main
#include "../../linux/src/main.cpp"
#undef main
#include <cassert>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>

static void pump(int ms = 40) {
    gdk_display_flush(gdk_display_get_default());
    auto until = g_get_monotonic_time() + 1000 * ms;
    do {
        while (gtk_events_pending()) gtk_main_iteration();
        g_usleep(1000);
    } while (g_get_monotonic_time() < until);
}

static GtkWidget* findWidget(GtkWidget* root, GType type) {
    if (G_TYPE_CHECK_INSTANCE_TYPE(root, type)) return root;
    if (!GTK_IS_CONTAINER(root)) return nullptr;
    GList* children = gtk_container_get_children(GTK_CONTAINER(root));
    GtkWidget* found = nullptr;
    for (auto* p = children; p && !found; p = p->next)
        found = findWidget(GTK_WIDGET(p->data), type);
    g_list_free(children);
    return found;
}

static void checkDropdown(GtkWidget* widget) {
    assert(widget);
    auto* combo = GTK_COMBO_BOX(widget);
    auto* top = gtk_widget_get_toplevel(widget);
    auto* win = gtk_widget_get_window(top);
    auto* display = GDK_WINDOW_XDISPLAY(win);
    XSetInputFocus(display, GDK_WINDOW_XID(win), RevertToParent, CurrentTime);
    pump();
    int x, y, ox, oy;
    gdk_window_get_origin(win, &ox, &oy);
    const bool translated = gtk_widget_translate_coordinates(widget, top, 0, 0, &x, &y);
    assert(translated);
    x += ox;
    y += oy + gtk_widget_get_allocated_height(widget) / 2;
    const int width = gtk_widget_get_allocated_width(widget);
    auto shown = [&] {
        gboolean visible;
        g_object_get(combo, "popup-shown", &visible, nullptr);
        return visible;
    };
    auto move = [&](int px, int py) { XTestFakeMotionEvent(display, -1, px, py, 0); pump(); };
    auto button = [&](bool down, int ms = 40) { XTestFakeButtonEvent(display, 1, down, 0); pump(ms); };
    auto key = [&](KeySym sym) {
        auto code = XKeysymToKeycode(display, sym);
        XTestFakeKeyEvent(display, code, True, 0);
        XTestFakeKeyEvent(display, code, False, 0);
        pump();
    };
    // Use the popup’s actual row geometry so fonts, padding and popup placement can vary.
    auto pointAtRow = [&](int row) {
        auto* tree = GTK_TREE_VIEW(findWidget(gtk_grab_get_current(), GTK_TYPE_TREE_VIEW));
        assert(tree);
        GdkRectangle cell;
        auto* path = gtk_tree_path_new_from_indices(row, -1);
        gtk_tree_view_get_cell_area(tree, path, nullptr, &cell);
        gtk_tree_path_free(path);
        int tx, ty;
        gdk_window_get_origin(gtk_tree_view_get_bin_window(tree), &tx, &ty);
        move(tx + width / 2, ty + cell.y + cell.height / 2);
    };
    // The default GTK menu used to dismiss itself on this longer stationary click.
    assert(gtk_combo_box_get_active(combo) == 0);
    move(x + width - 12, y);
    button(true, 650);
    assert(shown());
    button(false);
    assert(shown() && gtk_combo_box_get_active(combo) == 0);
    key(XK_Escape);
    assert(!shown() && gtk_combo_box_get_active(combo) == 0);

    move(x + width / 2, y);
    button(true);
    button(false);
    assert(shown());
    move(ox + 5, oy + 5);
    button(true);
    button(false);
    assert(!shown() && gtk_combo_box_get_active(combo) == 0);

    move(x + width / 2, y);
    button(true);
    button(false);
    assert(shown());
    pointAtRow(1);
    button(true);
    button(false);
    assert(!shown() && gtk_combo_box_get_active(combo) == 1);

    move(x + width - 12, y);
    button(true);
    pointAtRow(0);
    button(false);
    assert(!shown() && gtk_combo_box_get_active(combo) == 0);

    gtk_widget_grab_focus(widget);
    pump();
    key(XK_space);
    assert(shown());
    key(XK_Down);
    key(XK_Return);
    assert(!shown() && gtk_combo_box_get_active(combo) == 1);
}

static GdkRGBA color(GtkWidget* widget, const char* property) {
    GdkRGBA* value = nullptr;
    gtk_style_context_get(gtk_widget_get_style_context(widget), gtk_widget_get_state_flags(widget),
                          property, &value, nullptr);
    assert(value);
    GdkRGBA result = *value;
    gdk_rgba_free(value);
    return result;
}

static void checkTheme(GtkWidget* window, GtkWidget* label = nullptr) {
    // Xvfb has no window manager to supply the backdrop state.
    GtkWidget* reference = GTK_IS_DIALOG(window) ? gtk_dialog_new() : gtk_window_new(GTK_WINDOW_TOPLEVEL);
    auto* referenceLabel = gtk_label_new("100%");
    auto* content = GTK_IS_DIALOG(reference) ? gtk_dialog_get_content_area(GTK_DIALOG(reference)) : reference;
    gtk_container_add(GTK_CONTAINER(content), referenceLabel);
    for (bool inactive : {false, true, false, true}) {
        for (auto* w : {window, reference}) {
            if (inactive) gtk_widget_set_state_flags(w, GTK_STATE_FLAG_BACKDROP, FALSE);
            else gtk_widget_unset_state_flags(w, GTK_STATE_FLAG_BACKDROP);
        }
        auto actual = color(window, "background-color");
        auto expected = color(reference, "background-color");
        assert(gdk_rgba_equal(&actual, &expected));
        if (label) {
            assert(bool(gtk_widget_get_state_flags(label) & GTK_STATE_FLAG_BACKDROP) == inactive);
            auto text = color(label, "color");
            auto nativeText = color(referenceLabel, "color");
            assert(gdk_rgba_equal(&text, &nativeText));
        }
    }
    gtk_widget_destroy(reference);
}

int main(int argc, char** argv) {
    // Only inject input into the private display created by check.sh.
    if (g_strcmp0(g_getenv("KUROCAT_TEST_DISPLAY"), g_getenv("DISPLAY")) || !g_getenv("DISPLAY")) return 2;
    gtk_init(&argc, &argv);
    g_object_set(gtk_settings_get_default(), "gtk-enable-animations", FALSE, nullptr);
    LinuxApp app;
    g_app = &app;
    showPluginSettingsWindow();
    checkTheme(app.pluginSettingsWindow);
    gtk_widget_destroy(app.pluginSettingsWindow);

    showSettingsWindow();
    checkDropdown(app.setEyeCombo);
    assert(static_cast<int>(app.settings.eyeTheme) == 1);
    checkTheme(app.settingsWindow, app.setScaleLabel);

    auto& manifest = app.plugins.plugins.emplace_back().spec.manifest;
    manifest.id = "combo-test";
    manifest.name = "Combo test";
    auto& item = manifest.settingsSchema.emplace_back();
    item.key = "mode";
    item.type = kuro_plugin::SettingType::Select;
    item.options = {{"one", "One", "One"}, {"two", "Two", "Two"}};
    showPluginSettingsWindow();
    checkDropdown(findWidget(app.pluginSettingsWindow, GTK_TYPE_COMBO_BOX));
    assert(app.plugins.plugins.front().config.at("mode").asString("") == "two");
    checkTheme(app.pluginSettingsWindow);
    gtk_widget_destroy(app.pluginSettingsWindow);
    showGamepadPrompt(app, 1);
    checkDropdown(findWidget(app.gamepadPrompt, GTK_TYPE_COMBO_BOX));
    checkTheme(app.gamepadPrompt);
    dismissGamepadPrompt(app);
    gtk_widget_destroy(app.settingsWindow);
    std::printf("PASS: %s settings, plugins and gamepad prompt (focus, click, drag, keyboard)\n", g_getenv("GTK_THEME"));
}
