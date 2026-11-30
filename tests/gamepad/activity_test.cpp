#include "../../shared/Gamepad.hpp"
#include <cassert>
#include <iostream>

int main() {
    using namespace kuropad;
    assert(blocked(0x10f5,0x7012));
    assert(!blocked(0x1532,0x0a4c));

    std::uint64_t clock = 0;
    Activity first, second;
    Input input;
    assert(!first.record(input,clock));
    input.x = 0.10f; // Inside the shared stick deadzone.
    assert(!first.record(input,clock));
    input.x = 0.55f;
    assert(first.record(input,clock) && first.order == 1);
    assert(!first.record(input,clock)); // A held stick is not repeated activity.

    input = {};
    assert(!first.record(input,clock));
    input.keys = bit(South);
    assert(first.record(input,clock) && first.order == 2);
    assert(!first.record(input,clock));
    input.keys = 0;
    assert(!first.record(input,clock));
    input.keys = bit(South);
    assert(first.record(input,clock) && first.order == 3);

    Input trigger;
    trigger.lt = 0.15f;
    assert(!second.record(trigger,clock));
    trigger.lt = 0.50f;
    assert(second.record(trigger,clock) && second.order == 4);
    assert(second.order > first.order);
    assert(!second.record(trigger,clock));

    CombinedInput combined;
    combined.update(true,0,10);
    assert(combined.gamepadOwnsPaws);
    combined.update(true,0,10); // Idle preserves the current surface.
    assert(combined.gamepadOwnsPaws);
    combined.update(true,12,10);
    assert(!combined.gamepadOwnsPaws);
    combined.update(true,12,10);
    assert(!combined.gamepadOwnsPaws);
    combined.update(true,12,13);
    assert(combined.gamepadOwnsPaws);
    combined.update(false,14,13); // Exclusive mode always gives paws to the controller.
    assert(combined.gamepadOwnsPaws);
    combined.update(true,14,13);
    assert(!combined.gamepadOwnsPaws);

    std::cout << "gamepad activity arbitration passed\n";
}
