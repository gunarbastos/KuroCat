#include <cassert>
#include <iostream>

#include "../../linux/src/WaylandCursorTracker.hpp"

int main() {
    // An accessible keyboard/controller does not make evdev a valid pointer source.
    // Without an opened REL_X/REL_Y device, retain the partial XWayland fallback.
    Pt motion = WaylandCursorTracker::chooseRelativeMotion(
        false, Pt{0.0f, 0.0f}, Pt{21.0f, -7.0f});
    assert(motion.x == 21.0f && motion.y == -7.0f);
    motion = WaylandCursorTracker::chooseRelativeMotion(
        true, Pt{13.0f, 4.0f}, Pt{99.0f, 99.0f});
    assert(motion.x == 13.0f && motion.y == 4.0f);

    WaylandCursorTracker tracker;

    // Initial logical GDK sample on the 3440px-wide primary monitor.
    Pt p = tracker.update(std::nullopt, Pt{3428.0f, 1528.0f}, Pt{6856.0f, 3056.0f}, Pt{});
    assert(p.x == 3428.0f && p.y == 1528.0f);
    assert(tracker.exact());

    // XWayland may keep returning the doubled/stale sample. Relative input
    // must nevertheless carry the cursor across the x=4520 monitor boundary.
    p = tracker.update(std::nullopt, std::nullopt, Pt{6856.0f, 3056.0f}, Pt{1100.0f, -200.0f});
    assert(p.x == 4528.0f && p.y == 1328.0f);
    assert(!tracker.exact());

    // Petting supplies a new exact local anchor; leaving the cat must resume
    // tracking instead of freezing until the old elected monitor is entered.
    p = tracker.update(Pt{3500.0f, 1600.0f}, std::nullopt, std::nullopt, Pt{});
    assert(p.x == 3500.0f && p.y == 1600.0f && tracker.exact());
    p = tracker.update(std::nullopt, std::nullopt, Pt{9000.0f, 9000.0f}, Pt{-900.0f, -100.0f});
    assert(p.x == 2600.0f && p.y == 1500.0f);

    std::cout << "PASS: Wayland cursor selects a real pointer source, crosses monitors, and re-anchors after petting\n";
}
