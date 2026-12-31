// Exercise real controls and persistence without starting global input, audio or the updater.
#define main kurocat_application_main
#include "../../linux/src/main.cpp"
#undef main
#include <cassert>

static GtkWidget* findButton(GtkWidget* root, const char* title) {
    if (GTK_IS_BUTTON(root) && !g_strcmp0(gtk_button_get_label(GTK_BUTTON(root)), title)) return root;
    if (!GTK_IS_CONTAINER(root)) return nullptr;
    GList* children = gtk_container_get_children(GTK_CONTAINER(root));
    GtkWidget* found = nullptr;
    for (GList* c = children; c && !found; c = c->next)
        found = findButton(GTK_WIDGET(c->data), title);
    g_list_free(children);
    return found;
}

int main(int argc, char** argv) {
    if (!std::getenv("KUROCAT_COMPARISON_TEST_HOME") ||
        g_strcmp0(std::getenv("KUROCAT_COMPARISON_TEST_HOME"), std::getenv("XDG_CONFIG_HOME"))) return 2;
    gtk_init(&argc, &argv);
    LinuxApp app;
    g_app = &app;
    auto checkDefaults = [](const ImplementationComparison& c) {
        assert(c.purrSelection() == 2 && c.upstreamCursor);
        assert(!c.upstreamReconnect && !c.upstreamGamepad && !c.upstreamTray && !c.upstreamPosition);
    };
    checkDefaults(app.settings.comparison);
    // A pre-comparison profile has no implementation keys. Keep its sound preferences.
    const auto dir = CatSettings::configPath();
    g_mkdir_with_parents(dir.c_str(), 0700);
    std::ofstream(dir + "/config.ini") << "purrSound=0\nkeySoundVolume=18\n";
    CatSettings upgraded;
    upgraded.load();
    checkDefaults(upgraded.comparison);
    assert(!upgraded.purrSound && upgraded.keySoundVolume == 18);
    app.settings.language = kuro_i18n::LANG_EN;
    kuro_i18n::currentLanguage() = app.settings.language;
    app.settings.keyboardForm = KeyboardForm::Advantage360;
    app.settings.combineControllerKeyboard = true;
    app.settings.virtualDesktopId = "test-desktop";
    app.settings.suppressAutoUpdatePrompt = true;
    app.settings.purrMode = 2;
    app.settings.keySoundVolume = 35;
    applyTrayBackend(app);
    showSettingsWindow();
    auto& controls = app.comparisonControls;
    assert(controls.size() == 6);
    auto verify = [&](int mask, bool paused = false) {
        CatSettings saved;
        saved.load();
        for (size_t i = 0; i < controls.size(); ++i) {
            const bool expected = mask & (1 << i);
            const auto& control = controls[i];
            const int index = (i == 0 && paused) ? 2 : int(expected);
            assert(gtk_combo_box_get_active(GTK_COMBO_BOX(control.first)) == index);
            assert(app.settings.comparison.*control.second == expected);
            assert(saved.comparison.*control.second == expected);
        }
        assert(saved.comparison.forkPurrPauses == paused);
        assert(app.settings.comparison.forkPurrPauses == paused);
        assert(saved.keyboardForm == KeyboardForm::Advantage360 && saved.combineControllerKeyboard);
        assert(saved.suppressAutoUpdatePrompt && saved.virtualDesktopId == "test-desktop");
        assert(saved.keySoundVolume == 35 && saved.purrMode == 2 && saved.purrSound);
        assert(gtk_combo_box_get_active(GTK_COMBO_BOX(app.setPurrCombo)) == ((mask & 1) ? 2 : 1));
    };
    app.settings.save();
    verify(2, true);
    auto* stack = gtk_widget_get_ancestor(controls.front().first, GTK_TYPE_STACK);
    gtk_stack_set_visible_child_name(GTK_STACK(stack), "comparison");
    for (int i = 0; i < 10; ++i) {
        while (gtk_events_pending()) gtk_main_iteration();
        g_usleep(10000);
    }
    if (argc > 1) {
        GdkWindow* w = gtk_widget_get_window(app.settingsWindow);
        GdkPixbuf* pixels = gdk_pixbuf_get_from_window(w, 0, 0, gdk_window_get_width(w), gdk_window_get_height(w));
        assert(pixels && gdk_pixbuf_save(pixels, argv[1], "png", nullptr, nullptr));
        g_object_unref(pixels);
    }
    auto click = [&](const char* name) {
        GtkWidget* button = findButton(stack, name);
        assert(button);
        gtk_button_clicked(GTK_BUTTON(button));
    };
    click("Reset to Fork");
    verify(0);
    for (size_t i = 0; i < controls.size(); ++i) {
        gtk_combo_box_set_active(GTK_COMBO_BOX(controls[i].first), 1);
        verify(1 << i);
        gtk_combo_box_set_active(GTK_COMBO_BOX(controls[i].first), 0);
        verify(0);
    }
    // Walk the original binary choices, changing one setting at a time (Gray code).
    int previous = 0;
    for (int n = 1; n <= 64; ++n) {
        const int mask = n == 64 ? 0 : (n ^ (n >> 1));
        for (size_t i = 0; i < controls.size(); ++i) {
            if ((previous ^ mask) & (1 << i))
                gtk_combo_box_set_active(GTK_COMBO_BOX(controls[i].first), (mask >> i) & 1);
        }
        verify(mask);
        previous = mask;
    }
    // Walk the 32 remaining combinations with the third purr choice.
    gtk_combo_box_set_active(GTK_COMBO_BOX(controls.front().first), 2);
    verify(0, true);
    for (int n = 1; n <= 32; ++n) {
        const int mask = n == 32 ? 0 : (n ^ (n >> 1)) << 1;
        for (size_t i = 1; i < controls.size(); ++i) {
            if ((previous ^ mask) & (1 << i))
                gtk_combo_box_set_active(GTK_COMBO_BOX(controls[i].first), (mask >> i) & 1);
        }
        verify(mask, true);
        previous = mask;
    }
    gtk_widget_destroy(app.settingsWindow);
    app.settings = CatSettings{};
    app.settings.load();
    showSettingsWindow();
    verify(0, true);
    stack = gtk_widget_get_ancestor(controls.front().first, GTK_TYPE_STACK);
    click("Preview purr");
    assert(app.purrPreviewUntil > nowSeconds());
    click("Reset to Fork");
    verify(0);
    assert(app.purrPreviewUntil == 0);
    gtk_combo_box_set_active(GTK_COMBO_BOX(controls.front().first), 2);
    click("Reset to Upstream");
    verify(63);
    assert(app.trayIcon);
    gtk_combo_box_set_active(GTK_COMBO_BOX(controls[1].first), 0);
    verify(61);
    gtk_widget_destroy(app.settingsWindow);
    app.settings = CatSettings{};
    app.settings.load();
    showSettingsWindow();
    verify(61);
    stack = gtk_widget_get_ancestor(controls.front().first, GTK_TYPE_STACK);
    click("Reset to Fork");
    verify(0);
    gtk_combo_box_set_active(GTK_COMBO_BOX(app.setPurrCombo), 0);
    assert(!app.settings.purrSound && app.settings.purrMode == 2);
    assert(!gtk_widget_get_sensitive(app.previewPurrButton));
    click("Reset to Upstream");
    assert(gtk_widget_get_sensitive(app.previewPurrButton));
    click("Restore defaults");
    checkDefaults(app.settings.comparison);
    assert(!gtk_widget_get_sensitive(app.previewPurrButton));
    assert(!app.settings.purrSound && app.settings.keySoundVolume == 35);
    click("Reset to Fork");
    assert(!gtk_widget_get_sensitive(app.previewPurrButton));
    click("Restore defaults");
    CatSettings restored;
    restored.load();
    checkDefaults(restored.comparison);
    assert(!restored.purrSound && restored.keyboardForm == KeyboardForm::Advantage360);
    assert(restored.virtualDesktopId == "test-desktop" && restored.combineControllerKeyboard);
    gtk_widget_destroy(app.settingsWindow);
    g_app = nullptr;
    std::puts("PASS: 96 GTK combinations, defaults, upgrade, resets, reload and unrelated preferences");
}
