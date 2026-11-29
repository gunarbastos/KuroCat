#pragma once

#include <optional>
#include "KeyMap.hpp"

/// Maintains a cursor estimate in GTK's logical desktop coordinate space.
/// Absolute XWayland samples are accepted only for initialisation; after a
/// local surface event establishes an exact anchor, accessible kernel raw
/// motion keeps the estimate moving across native Wayland surfaces and
/// monitor boundaries.
class WaylandCursorTracker {
public:
    static Pt chooseRelativeMotion(bool hasEvdevPointer,
                                   Pt evdevMotion,
                                   Pt xwaylandMotion) {
        return hasEvdevPointer ? evdevMotion : xwaylandMotion;
    }

    Pt update(const std::optional<Pt>& localAnchor,
              const std::optional<Pt>& gdkInitial,
              const std::optional<Pt>& xwaylandInitial,
              Pt relativeMotion) {
        if (localAnchor) {
            position_ = *localAnchor;
            initialized_ = true;
            exact_ = true;
            return position_;
        }

        if (!initialized_) {
            if (gdkInitial) {
                position_ = *gdkInitial;
                exact_ = true;
            } else if (xwaylandInitial) {
                position_ = *xwaylandInitial;
                exact_ = false;
            }
            initialized_ = gdkInitial.has_value() || xwaylandInitial.has_value();
            return position_;
        }

        position_.x += relativeMotion.x;
        position_.y += relativeMotion.y;
        if (relativeMotion.x != 0.0f || relativeMotion.y != 0.0f) exact_ = false;
        return position_;
    }

    bool initialized() const { return initialized_; }
    bool exact() const { return exact_; }
    Pt position() const { return position_; }

private:
    Pt position_ = { 0.0f, 0.0f };
    bool initialized_ = false;
    bool exact_ = false;
};
