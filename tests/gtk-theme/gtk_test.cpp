// Exercise the real dialogs without starting input, audio, the updater or the pet.
#define main kurocat_application_main
#include "../../linux/src/main.cpp"
#undef main
#include <cassert>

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
    gtk_init(&argc, &argv);
    g_object_set(gtk_settings_get_default(), "gtk-enable-animations", FALSE, nullptr);
    LinuxApp app;
    g_app = &app;
    showPluginSettingsWindow();
    checkTheme(app.pluginSettingsWindow);
    gtk_widget_destroy(app.pluginSettingsWindow);

    showSettingsWindow();
    checkTheme(app.settingsWindow, app.setScaleLabel);
    showPluginSettingsWindow();
    checkTheme(app.pluginSettingsWindow);
    gtk_widget_destroy(app.pluginSettingsWindow);
    showGamepadPrompt(app, 1);
    checkTheme(app.gamepadPrompt);
    dismissGamepadPrompt(app);
    gtk_widget_destroy(app.settingsWindow);
    std::printf("PASS: %s active and inactive settings, plugins and gamepad prompt\n", g_getenv("GTK_THEME"));
}
