#include "../../linux/src/CatRenderer.hpp"
#include <cairo.h>
#include <cassert>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <unordered_set>

static bool overlaps(const KeyboardKeyRect& a, const KeyboardKeyRect& b) {
    constexpr float eps = 0.001f;
    return a.x + eps < b.x + b.width && b.x + eps < a.x + a.width &&
           a.y + eps < b.y + b.height && b.y + eps < a.y + a.height;
}

// Exercise the full reach, carry and release path, including the extremes of the drag springs.
static void checkSplitCarry() {
    using namespace kurorig;
    for (bool level : {false, true}) {
        KeyboardLayout::levelKeyboard() = level;
        for (float swing : {-0.87f, 0.0f, 0.87f}) {
            for (int i = 0; i <= 100; ++i) {
                float lift = i / 100.0f;
                float gap[2]{};
                for (int side : {-1, 1}) {
                    Pt start = side < 0 ? CatPhysics::LeftPawRest : CatPhysics::RightPawRest;
                    auto half = splitcarry::half(side, lift, {180, 124}, start, swing, -swing);
                    const auto& deck = half.deck;
                    if (lift == 0) {
                        assert(half.paw.x == start.x && half.paw.y == start.y);
                        assert(deck.center.x == deck.source.x && deck.center.y == deck.source.y);
                        assert(deck.scale == 1 && deck.angle == 0);
                    }
                    if (lift >= Advantage360ReachEnd) {
                        Pt contact = deck.mapOffset(-side * Advantage360GripInset, Advantage360GripDrop);
                        assert(std::hypot(contact.x - half.paw.x, contact.y - half.paw.y) < 0.001f);
                    }
                    float inner = side < 0 ? Advantage360DeckLeftU1 : Advantage360DeckRightU0;
                    float limit = side < 0 ? 0.0f : CanvasWidth;
                    for (float v : {Advantage360DeckV0, Advantage360DeckV1}) {
                        Pt edge = KeyboardLayout::screenQuadPoint(inner, v);
                        for (float depth : {0.0f, 6.0f}) {
                            Pt corner = deck.mapOffset(edge.x - deck.source.x, edge.y + depth - deck.source.y);
                            limit = side < 0 ? std::max(limit, corner.x) : std::min(limit, corner.x);
                        }
                    }
                    gap[side > 0] = limit;
                }
                assert(gap[1] - gap[0] > 1.0f);
            }
        }
    }

    // Render with distinctive colors so a single board, a lost half or a mouse
    // left on the desk cannot pass by just getting the geometry math right.
    CatSettings settings;
    settings.keyboardForm = KeyboardForm::Advantage360;
    settings.keyboardMarquee = false;
    CatPhysics physics;
    physics.setDragging(true);
    physics.scruffDrag.value = 1;
    physics.scruffHoldTime = 1;
    physics.musicIntensity = 1;
    auto kb = KeyboardSkinSpec::builtInTheme(0);
    kb.mouseBody = SkinColor::rgba(1, 0, 0);
    kb.key = kb.deck = kb.base = SkinColor::rgba(0, 0, 1);
    for (bool flipped : {false, true}) {
        settings.flipHorizontal = flipped;
        auto* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 360, 320);
        auto* cr = cairo_create(surface);
        CatRenderer::draw(cr, physics, settings, builtInSkin(CatCoatTheme::ClassicBlack), kb);
        assert(cairo_status(cr) == CAIRO_STATUS_SUCCESS);
        cairo_destroy(cr);
        cairo_surface_flush(surface);
        int left = 0, right = 0, red = 0;
        int x0 = 360, x1 = 0, y0 = 320, y1 = 0;
        for (int y = 0; y < 320; ++y) {
            auto* row = reinterpret_cast<const uint32_t*>(cairo_image_surface_get_data(surface)
                                                       + y * cairo_image_surface_get_stride(surface));
            for (int x = 0; x < 360; ++x) {
                uint32_t color = row[x];
                if (color == 0xffff0000u) {
                    ++red;
                    x0 = std::min(x0, x); x1 = std::max(x1, x);
                    y0 = std::min(y0, y); y1 = std::max(y1, y);
                }
                if (color == 0xff0000ffu) {
                    assert(y > 115 && y < 225 && std::abs(x - 180) > 6);
                    if (x < 180) ++left; else ++right;
                }
            }
        }
        assert(left > 200 && right > 200);
        assert(red > 200 && x0 > 155 && x1 < 205 && y0 > 85 && y1 < 125);
        assert(x1 - x0 > y1 - y0);
        cairo_surface_destroy(surface);
    }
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
    if (advantage) checkSplitCarry();
    std::printf("PASS: %s keyboard — %zu keys, %zu deck(s), headless render %s\n",
                advantage ? "Advantage 360" : "Compact 65%", caps.size(), decks.size(), argv[2]);
    return 0;
}
