#pragma once
#include "Rig.hpp"
#include <algorithm>
#include <cmath>

// Included after the platform KeyMap.hpp for Pt and KeyboardLayout.
// All positions are local to the hanging cat, before the body pendulum.
namespace splitcarry {
enum class Side { Both, Left, Right };
inline bool includes(Side side, bool viewerLeft) {
    return side == Side::Both || (side == Side::Left) == viewerLeft;
}

struct Transform {
    Pt source, center;
    float angle, scale;
    Pt mapOffset(float x, float y) const {
        float c = std::cos(angle), s = std::sin(angle);
        return {center.x + scale * (x*c - y*s), center.y + scale * (x*s + y*c)};
    }
};

inline float ease(float a, float b, float value) {
    float t = std::clamp((value-a)/(b-a), 0.0f, 1.0f);
    return t*t*(3.0f-2.0f*t);
}

inline Pt mix(Pt a, Pt b, float t) {
    return {a.x + (b.x-a.x)*t, a.y + (b.y-a.y)*t};
}

struct Half {
    Transform deck;
    Pt paw;
};

// The seated renderer draws idle paws relative to the torso, but active
// paws (typing or using the mouse) already have canvas coordinates.
inline Pt seatedPaw(Pt live, Pt rest, float idleX) {
    if (std::hypot(live.x - rest.x, live.y - rest.y) < 6) live.x = idleX;
    return live;
}

// Reach while the decks are still on the desk. Once grasped, each paw
// uses a fixed point on its own moving deck, including on the way down.
inline Half half(int side, float lift, Pt shoulder, Pt restingPaw, float sway, float vertical) {
    using namespace kurorig;
    const float u = side < 0 ? (Advantage360DeckLeftU0 + Advantage360DeckLeftU1)*0.5f
                             : (Advantage360DeckRightU0 + Advantage360DeckRightU1)*0.5f;
    Pt source = KeyboardLayout::screenQuadPoint(u, 0.5f);
    float t = ease(Advantage360ReachEnd, Advantage360CarryEnd, lift);
    float spread = Advantage360CarrySpread * 4*t*(1-t);
    Pt target = {shoulder.x + side*Advantage360CarryX,
                 shoulder.y + Advantage360CarryY + Advantage360CarryBob*(vertical + side*sway)};
    Pt center = mix(source, target, t);
    center.x += side*spread;
    Transform deck{source, center, t*(side*Advantage360CarryAngle + sway*Advantage360CarrySway),
                   1 + (Advantage360CarryScale-1)*t};
    Pt grip = deck.mapOffset(-side*Advantage360GripInset, Advantage360GripDrop);
    return {deck, mix(restingPaw, grip, ease(0, Advantage360ReachEnd, lift))};
}

inline Transform mouse(float lift, Pt source, Pt head, Pt muzzle, float headScale, float tilt) {
    using namespace kurorig;
    float t = ease(0, Advantage360MouseLiftEnd, lift);
    float scale = Advantage360MouseScale * headScale;
    Transform face{{}, head, tilt, headScale};
    Pt target = face.mapOffset(muzzle.x, muzzle.y + Advantage360MouseRadius*Advantage360MouseScale*Advantage360MouseProfile);
    Pt center = mix(source, target, t);
    center.y -= Advantage360MouseArc * 4*t*(1-t);
    return {source, center, t*(tilt - 1.57079633f - Advantage360MouseAngle), 1+(scale-1)*t};
}
} // namespace splitcarry
