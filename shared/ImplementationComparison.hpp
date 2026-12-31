#pragma once

// False selects the fork. Keep preference names stable across platforms and releases.
struct ImplementationComparison {
    bool upstreamPurr = false;
    bool upstreamGamepad = false;
#ifdef __linux__
    bool upstreamCursor = false;
    bool upstreamReconnect = false;
    bool upstreamTray = false;
    bool upstreamPosition = false;
#endif

    void reset(bool upstream) {
        upstreamPurr = upstreamGamepad = upstream;
#ifdef __linux__
        upstreamCursor = upstreamReconnect = upstreamTray = upstreamPosition = upstream;
#endif
    }
};
