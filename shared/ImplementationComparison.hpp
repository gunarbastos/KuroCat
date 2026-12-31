#pragma once

// False selects the fork. Keep preference names stable across platforms and releases.
struct ImplementationComparison {
    bool upstreamPurr = false;
    bool forkPurrPauses = false;
    int purrSelection() const { return upstreamPurr ? 1 : (forkPurrPauses ? 2 : 0); }
    void selectPurr(int index) {
        upstreamPurr = index == 1;
        forkPurrPauses = index == 2;
    }

    bool upstreamGamepad = false;
#ifdef __linux__
    bool upstreamCursor = false;
    bool upstreamReconnect = false;
    bool upstreamTray = false;
    bool upstreamPosition = false;
#endif

    void reset(bool upstream) {
        selectPurr(upstream ? 1 : 0);
        upstreamGamepad = upstream;
#ifdef __linux__
        upstreamCursor = upstreamReconnect = upstreamTray = upstreamPosition = upstream;
#endif
    }
};
