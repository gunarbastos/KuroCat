#include "../../linux/src/CatRenderer.hpp"
#include <cairo.h>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <unordered_set>

static bool overlaps(const KeyboardKeyRect& a, const KeyboardKeyRect& b) {
    constexpr float eps = 0.001f;
    return a.x + eps < b.x + b.width && b.x + eps < a.x + a.width &&
           a.y + eps < b.y + b.height && b.y + eps < a.y + a.height;
}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s compact|advantage output.png\n", argv[0]);
        return 2;
    }
    const bool advantage = std::string(argv[1]) == "advantage";
    KeyboardLayout::form() = advantage ? KeyboardForm::Advantage360 : KeyboardForm::Compact65;
    KeyboardLayout::levelKeyboard() = true;

    const auto& caps = KeyboardLayout::keycaps();
    const auto& decks = KeyboardLayout::deckRects();
    const size_t expectedKeyCount = advantage ? 68u : 63u;
    if (caps.size() != expectedKeyCount || decks.size() != (advantage ? 2u : 1u)) {
        std::fprintf(stderr, "unexpected layout size: keys=%zu decks=%zu\n", caps.size(), decks.size());
        return 1;
    }
    for (size_t i = 0; i < caps.size(); ++i) {
        KeyboardKeyRect a = KeyboardLayout::keyRect(caps[i]);
        if (a.x < 0.0f || a.y < 0.0f || a.x + a.width > 1.0f || a.y + a.height > 1.0f) {
            std::fprintf(stderr, "key %zu outside layout bounds\n", i);
            return 1;
        }
        for (size_t j = i + 1; j < caps.size(); ++j) {
            KeyboardKeyRect b = KeyboardLayout::keyRect(caps[j]);
            if (overlaps(a, b)) {
                std::fprintf(stderr, "keys %zu and %zu overlap\n", i, j);
                return 1;
            }
        }
    }
    if (advantage) {
        const std::vector<std::vector<PhysicalKey>> leftRows = {
            {PhysicalKey::Equal, PhysicalKey::K1, PhysicalKey::K2, PhysicalKey::K3, PhysicalKey::K4, PhysicalKey::K5},
            {PhysicalKey::Tab, PhysicalKey::Q, PhysicalKey::W, PhysicalKey::E, PhysicalKey::R, PhysicalKey::T},
            {PhysicalKey::Escape, PhysicalKey::A, PhysicalKey::S, PhysicalKey::D, PhysicalKey::F, PhysicalKey::G},
            {PhysicalKey::LeftShift, PhysicalKey::Z, PhysicalKey::X, PhysicalKey::C, PhysicalKey::V, PhysicalKey::B},
            {PhysicalKey::Grave, PhysicalKey::CapsLock, PhysicalKey::ArrowLeft, PhysicalKey::ArrowRight}
        };
        const std::vector<std::vector<PhysicalKey>> rightRows = {
            {PhysicalKey::K6, PhysicalKey::K7, PhysicalKey::K8, PhysicalKey::K9, PhysicalKey::K0, PhysicalKey::Minus},
            {PhysicalKey::Y, PhysicalKey::U, PhysicalKey::I, PhysicalKey::O, PhysicalKey::P, PhysicalKey::Backslash},
            {PhysicalKey::H, PhysicalKey::J, PhysicalKey::K, PhysicalKey::L, PhysicalKey::Semicolon, PhysicalKey::Quote},
            {PhysicalKey::N, PhysicalKey::M, PhysicalKey::Comma, PhysicalKey::Period, PhysicalKey::Slash, PhysicalKey::RightShift},
            {PhysicalKey::ArrowUp, PhysicalKey::ArrowDown, PhysicalKey::LeftBracket, PhysicalKey::RightBracket}
        };
        const std::vector<PhysicalKey> leftThumbs = {PhysicalKey::Backspace, PhysicalKey::ForwardDelete,
            PhysicalKey::LeftControl, PhysicalKey::LeftOption, PhysicalKey::Home, PhysicalKey::End};
        const std::vector<PhysicalKey> rightThumbs = {PhysicalKey::PageDown, PhysicalKey::PageUp,
            PhysicalKey::LeftCommand, PhysicalKey::RightControl, PhysicalKey::Enter, PhysicalKey::Space};
        std::unordered_set<PhysicalKey> expected;
        auto rectFor = [&](PhysicalKey key) {
            for (const auto& cap : caps) if (cap.key == key) return KeyboardLayout::keyRect(cap);
            std::fprintf(stderr, "missing expected Advantage key\n");
            std::exit(1);
        };
        auto checkRows = [&](const std::vector<std::vector<PhysicalKey>>& rows, bool left) {
            float previousRowY = -1.0f;
            for (const auto& row : rows) {
                float previousX = -1.0f;
                float rowY = 0.0f;
                for (PhysicalKey key : row) {
                    expected.insert(key);
                    KeyboardKeyRect rect = rectFor(key);
                    float centerX = rect.x + rect.width * 0.5f;
                    if ((left && centerX >= 0.5f) || (!left && centerX < 0.5f) || centerX <= previousX) {
                        std::fprintf(stderr, "Advantage well side/order mismatch\n");
                        std::exit(1);
                    }
                    previousX = centerX;
                    rowY += rect.y / (float)row.size();
                }
                if (rowY <= previousRowY) {
                    std::fprintf(stderr, "Advantage row order mismatch\n");
                    std::exit(1);
                }
                previousRowY = rowY;
            }
        };
        checkRows(leftRows, true);
        checkRows(rightRows, false);
        auto checkThumbs = [&](const std::vector<PhysicalKey>& keys, bool left) {
            for (size_t i = 0; i < keys.size(); ++i) {
                expected.insert(keys[i]);
                KeyboardKeyRect rect = rectFor(keys[i]);
                if ((left && rect.x >= 0.5f) || (!left && rect.x < 0.5f)) {
                    std::fprintf(stderr, "Advantage thumb side mismatch\n");
                    std::exit(1);
                }
                if (i % 3 != 0 && rect.x <= rectFor(keys[i - 1]).x) {
                    std::fprintf(stderr, "Advantage thumb column order mismatch\n");
                    std::exit(1);
                }
                if (i >= 3 && rect.y <= rectFor(keys[i - 3]).y) {
                    std::fprintf(stderr, "Advantage thumb row order mismatch\n");
                    std::exit(1);
                }
            }
        };
        checkThumbs(leftThumbs, true);
        checkThumbs(rightThumbs, false);
        if (expected.size() != caps.size()) {
            std::fprintf(stderr, "Advantage key membership mismatch: expected=%zu actual=%zu\n", expected.size(), caps.size());
            return 1;
        }
        if (KeyboardLayout::prefersViewerLeftPawForKey(PhysicalKey::F) ||
            !KeyboardLayout::prefersViewerLeftPawForKey(PhysicalKey::J) ||
            KeyboardLayout::prefersViewerLeftPawForKey(PhysicalKey::Backspace) ||
            !KeyboardLayout::prefersViewerLeftPawForKey(PhysicalKey::Enter) ||
            KeyboardLayout::prefersViewerLeftPawForKey(PhysicalKey::Home) ||
            !KeyboardLayout::prefersViewerLeftPawForKey(PhysicalKey::PageUp)) {
            std::fprintf(stderr, "split-well paw assignment is inconsistent\n");
            return 1;
        }
        if (mapLinuxEvdevKey(KEY_HOME) != PhysicalKey::Home ||
            mapLinuxEvdevKey(KEY_END) != PhysicalKey::End ||
            mapLinuxEvdevKey(KEY_PAGEUP) != PhysicalKey::PageUp ||
            mapLinuxEvdevKey(KEY_PAGEDOWN) != PhysicalKey::PageDown) {
            std::fprintf(stderr, "navigation-key input mapping is inconsistent\n");
            return 1;
        }
    }

    CatSettings settings;
    settings.keyboardForm = advantage ? KeyboardForm::Advantage360 : KeyboardForm::Compact65;
    settings.showKeyLegends = true;
    settings.keyboardMarquee = false;
    settings.whiteOutline = true;
    CatPhysics physics;
    physics.time = 1.25f;
    physics.keyGlow[PhysicalKey::F] = 0.85f;
    physics.keyGlow[PhysicalKey::J] = 0.75f;
    physics.keyGlow[PhysicalKey::Space] = 0.65f;

    cairo_surface_t* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 720, 640);
    cairo_t* cr = cairo_create(surface);
    cairo_scale(cr, 2.0, 2.0);
    CatRenderer::draw(cr, physics, settings, builtInSkin(CatCoatTheme::ClassicBlack),
                      KeyboardSkinSpec::builtInTheme(0));
    cairo_destroy(cr);
    cairo_status_t status = cairo_surface_write_to_png(surface, argv[2]);
    cairo_surface_destroy(surface);
    if (status != CAIRO_STATUS_SUCCESS) {
        std::fprintf(stderr, "PNG write failed: %s\n", cairo_status_to_string(status));
        return 1;
    }
    std::printf("PASS: %s keyboard — %zu keys, %zu deck(s), headless render %s\n",
                advantage ? "Advantage 360" : "Compact 65%", caps.size(), decks.size(), argv[2]);
    return 0;
}
