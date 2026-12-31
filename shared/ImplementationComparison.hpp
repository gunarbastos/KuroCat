#pragma once

// Tested defaults for new profiles and upgrades without explicit comparison choices.
// The two all-Fork/all-Upstream presets below remain independent of these defaults.
struct ImplementationComparison {
    bool upstreamPurr = false;
    bool forkPurrPauses = true;
    int purrSelection() const { return upstreamPurr ? 1 : (forkPurrPauses ? 2 : 0); }
    void selectPurr(int index) {
        upstreamPurr = index == 1;
        forkPurrPauses = index == 2;
    }

    bool upstreamGamepad = false;
#ifdef __linux__
    bool upstreamCursor = true;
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
