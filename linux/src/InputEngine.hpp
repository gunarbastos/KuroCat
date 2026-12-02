#pragma once
#include <unordered_set>
#include <unordered_map>
#include <vector>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>
#include <atomic>
#include <functional>
#include <algorithm>
#include <chrono>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <cstdlib>
#include <optional>
#include "../../shared/UiLanguage.hpp"
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <linux/input.h>
#include <X11/Xlib.h>
#include <X11/extensions/XInput2.h>
#ifdef None
#undef None
#endif
#include "KeyMap.hpp"
#include "WaylandCursorTracker.hpp"

inline double nowSeconds() {
    static const auto start = std::chrono::steady_clock::now();
    auto cur = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(cur - start).count();
}

/// Dual-layer full-state Linux keyboard & mouse input engine (works on Ubuntu, Debian,
/// Arch, Fedora, Deepin, 统信 UOS, and 银河麒麟 Kylin!).
/// - Layer 1: X11 XInput2 (XI_RawKeyPress/Release/Button/Motion) — zero sudo on X11/UOS!
/// - Layer 2: Kernel evdev (/dev/input/event*) — works on Wayland + X11 + Steam games!
class InputEngine {
public:
    std::unordered_set<PhysicalKey> activeKeys;
    std::vector<PhysicalKey> pressedOrder;

    bool leftMouseDown = false;
    bool rightMouseDown = false;
    bool otherMouseDown = false;
    double lastMouseMoveTime = 0.0;
    double lastMouseClickTime = 0.0;
    double lastKeyActivityTime = 0.0;

    Pt lastCursorPos = { 0.0f, 0.0f };
    Pt mouseVelocity = { 0.0f, 0.0f };
    int totalKeystrokesToday = 0;

    std::atomic<bool> isXI2Active{false};
    std::atomic<bool> isEvdevActive{false};
    std::atomic<bool> isEvdevPointerActive{false};

    std::function<void(PhysicalKey, uint16_t)> onKeyDown;
    std::function<void(PhysicalKey)> onKeyUp;
    std::function<void(int, bool)> onMouseClick;

    ~InputEngine() { stop(); }

    void start() {
        running_ = true;
        xi2Thread_ = std::thread([this]() { runXI2Loop(); });
        evdevThread_ = std::thread([this]() { runEvdevLoop(); });
    }

    void stop() {
        running_ = false;
        if (xi2Thread_.joinable()) xi2Thread_.join();
        if (evdevThread_.joinable()) evdevThread_.join();
    }

    std::string statusText() const {
        if (waylandSession_ && !isEvdevPointerActive) {
            if (isXI2Active || isEvdevActive) {
                return kuro_i18n::tr("⚠️ Wayland 全局鼠标需 input 组权限 (当前仅 XWayland 窗口)", "⚠️ Wayland global pointer needs input-group access (XWayland windows only)", "⚠️ Для глобальной мыши Wayland нужна группа input (сейчас только окна XWayland)");
            }
            return kuro_i18n::tr("⚠️ Wayland 需加入 input 组以全局监听", "⚠️ On Wayland, join the input group for global monitoring", "⚠️ В Wayland добавьте пользователя в группу input для глобального отслеживания");
        }
        if (isEvdevActive && isXI2Active) return kuro_i18n::tr("🟢 硬件全状态监听中 (evdev + XInput2)", "🟢 Hardware input active (evdev + XInput2)", "🟢 Аппаратный ввод активен (evdev + XInput2)");
        if (isEvdevActive) return kuro_i18n::tr("🟢 内核硬件监听中 (evdev Wayland/X11)", "🟢 Kernel input active (evdev Wayland/X11)", "🟢 Ввод через ядро активен (evdev Wayland/X11)");
        if (isXI2Active) return kuro_i18n::tr("🟢 全局原始监听中 (XInput2 打字/游戏)", "🟢 Global raw input active (XInput2 typing/games)", "🟢 Глобальный raw-ввод активен (XInput2: набор и игры)");
        return kuro_i18n::tr("⚠️ Wayland 需加入 input 组以全局监听", "⚠️ On Wayland, join the input group for global monitoring", "⚠️ В Wayland добавьте пользователя в группу input для глобального отслеживания");
    }

    bool isWaylandSession() const { return waylandSession_; }
    bool hasExactCursorPosition() const { return !waylandSession_ || cursorPositionExact_; }

    void noteLocalPointerMotion(float x, float y) {
        if (!waylandSession_) return;
        std::lock_guard<std::mutex> lock(mu_);
        localCursor_ = Pt{x, y};
        evdevRelX_ = evdevRelY_ = 0.0f;
    }

    /// Drains queued events from background input threads and updates mouse velocity on main 60Hz loop.
    void pollAndDrain(float dt, float fallbackCursorX, float fallbackCursorY, bool hasFallbackCursor) {
        std::vector<RawEvt> batch;
        float relDx = 0.0f, relDy = 0.0f;
        float evdevDx = 0.0f, evdevDy = 0.0f;
        bool hasXCursor = false, newXCursor = false, xCursorOnWindow = false;
        float xCursorX = 0.0f, xCursorY = 0.0f;
        std::optional<Pt> localCursor;
        bool evHwOk = false, xiHwOk = false;
        std::unordered_set<PhysicalKey> evHw, xiHw;
        int evMouseMask = 0, xiMouseMask = 0;
        double evStamp = -10.0, xiStamp = -10.0;
        {
            std::lock_guard<std::mutex> lk(mu_);
            batch.swap(queue_);
            relDx = rawRelX_; rawRelX_ = 0.0f;
            relDy = rawRelY_; rawRelY_ = 0.0f;
            evdevDx = evdevRelX_; evdevRelX_ = 0.0f;
            evdevDy = evdevRelY_; evdevRelY_ = 0.0f;
            hasXCursor = hasXCursor_;
            newXCursor = newXCursor_; newXCursor_ = false;
            xCursorOnWindow = xCursorWindow_ != 0;
            xCursorX = xCursorX_;
            xCursorY = xCursorY_;
            localCursor.swap(localCursor_);
            evHwOk = hasEvdevHwSnapshot_;
            xiHwOk = hasXi2HwSnapshot_;
            evHw = evdevHwKeys_;
            xiHw = xi2HwKeys_;
            evMouseMask = evdevHwMouseMask_;
            xiMouseMask = xi2HwMouseMask_;
            evStamp = evdevHwStamp_;
            xiStamp = xi2HwStamp_;
        }

        double now = nowSeconds();
        for (const auto& e : batch) {
            if (e.isResetKeys) {
                if (!activeKeys.empty() && (now - lastKeyActivityTime > 0.30)) {
                    auto prev = activeKeys;
                    evdevKeys_.clear();
                    xi2Keys_.clear();
                    activeKeys.clear();
                    keyDownTime_.clear();
                    pressedOrder.clear();
                    for (PhysicalKey k : prev) {
                        if (onKeyUp) onKeyUp(k);
                    }
                }
            } else if (e.isMouseBtn) {
                updateMouseButton(e.mouseButton, e.isDown);
            } else {
                setKeyState(e.key, e.isDown, e.fromEvdev, e.keycode);
            }
        }

        if (!activeKeys.empty()) {
            bool checkEvdev = isEvdevActive && evHwOk && (now - evStamp < 1.2);
            bool checkXi2 = !checkEvdev && isXI2Active && xiHwOk && (now - xiStamp < 1.2);
            std::vector<PhysicalKey> stale;
            for (PhysicalKey k : activeKeys) {
                auto it = keyDownTime_.find(k);
                double held = (it != keyDownTime_.end()) ? (now - it->second) : 0.5;
                if (k == PhysicalKey::CapsLock && held > 0.45) {
                    stale.push_back(k);
                    continue;
                }
                if (held > 0.18) {
                    if (checkEvdev && evHw.count(k) == 0) stale.push_back(k);
                    else if (checkXi2 && xiHw.count(k) == 0) stale.push_back(k);
                    else if (!checkEvdev && !checkXi2 && held > 6.0) stale.push_back(k);
                }
            }
            for (PhysicalKey k : stale) forceReleaseKey(k);
        }

        bool checkEvMouse = isEvdevPointerActive && evHwOk && (now - evStamp < 1.2);
        bool checkXiMouse = !checkEvMouse && isXI2Active && xiHwOk && (now - xiStamp < 1.2);
        if (checkEvMouse || checkXiMouse) {
            int hwMask = checkEvMouse ? evMouseMask : xiMouseMask;
            if (leftMouseDown && leftBtnDownTime_ > 0.0 && (now - leftBtnDownTime_) > 0.18 && !(hwMask & 1)) {
                updateMouseButton(0, false);
            }
            if (rightMouseDown && rightBtnDownTime_ > 0.0 && (now - rightBtnDownTime_) > 0.18 && !(hwMask & 2)) {
                updateMouseButton(1, false);
            }
            if (otherMouseDown && otherBtnDownTime_ > 0.0 && (now - otherBtnDownTime_) > 0.18 && !(hwMask & 4)) {
                updateMouseButton(2, false);
            }
        }

        Pt cur = lastCursorPos;
        if (!waylandSession_) {
            if (hasXCursor) cur = { xCursorX, xCursorY };
            else if (hasFallbackCursor) cur = { fallbackCursorX, fallbackCursorY };
        } else {
            // Opening any evdev keyboard/controller is not evidence that we can read the
            // mouse. Prefer kernel motion only when an accessible REL_X/REL_Y device exists;
            // otherwise retain the partial XWayland raw-motion fallback.
            const Pt motion = WaylandCursorTracker::chooseRelativeMotion(
                isEvdevPointerActive.load(), Pt{evdevDx, evdevDy}, Pt{relDx, relDy});
            std::optional<Pt> exactAnchor = localCursor;
            if (!exactAnchor && xCursorOnWindow && newXCursor) {
                exactAnchor = Pt{xCursorX, xCursorY};
            }
            cur = waylandCursor_.update(
                exactAnchor,
                hasFallbackCursor ? std::optional<Pt>(Pt{fallbackCursorX, fallbackCursorY}) : std::nullopt,
                hasXCursor ? std::optional<Pt>(Pt{xCursorX, xCursorY}) : std::nullopt,
                motion);
            cursorPositionExact_ = waylandCursor_.exact();
        }

        float dx = cur.x - lastCursorPos.x;
        float dy = cur.y - lastCursorPos.y;
        if (!cursorInitialized_) {
            dx = 0.0f; dy = 0.0f;
            cursorInitialized_ = true;
        }
        lastCursorPos = cur;

        if (!waylandSession_ && std::fabs(dx) < 0.5f && std::fabs(dy) < 0.5f &&
            (std::fabs(relDx) > 0.5f || std::fabs(relDy) > 0.5f)) {
            dx = relDx;
            dy = relDy;
        }

        float dist = std::hypot(dx, dy);
        if (dist > 0.4f && dt > 0.001f) {
            lastMouseMoveTime = nowSeconds();
            mouseVelocity.x = dx / dt;
            mouseVelocity.y = dy / dt;
        } else {
            mouseVelocity.x *= 0.82f;
            mouseVelocity.y *= 0.82f;
        }

        now = nowSeconds();
        if (now - lastTabletScanTime_ > 2.5) {
            refreshTabletPresence(now);
        }
        while (!recentKeyTimes_.empty() && now - recentKeyTimes_.front() > 10.0) {
            recentKeyTimes_.pop_front();
        }
    }

    bool isTabletConnected() const {
        return tabletHardwareFound_;
    }

    static bool hasEvdevCapBit(const std::string& capPath, int bit) {
        std::ifstream f(capPath);
        if (!f) return false;
        std::string line;
        if (!std::getline(f, line)) return false;
        std::istringstream iss(line);
        std::vector<unsigned long> words;
        std::string tok;
        while (iss >> tok) {
            try {
                words.push_back(std::stoul(tok, nullptr, 16));
            } catch (...) {
                return false;
            }
        }
        if (words.empty()) return false;
        // sysfs lists capability bitmask words MSB-first; reverse to index from bit 0
        std::reverse(words.begin(), words.end());
        constexpr int bitsPerWord = (int)(sizeof(unsigned long) * 8);
        int wordIdx = bit / bitsPerWord;
        int bitIdx = bit % bitsPerWord;
        if (wordIdx < 0 || wordIdx >= (int)words.size()) return false;
        return ((words[wordIdx] >> bitIdx) & 1UL) != 0;
    }

    void refreshTabletPresence(double now) {
        lastTabletScanTime_ = now;
        bool found = false;
        if (DIR* dir = opendir("/sys/class/input")) {
            struct dirent* ent = nullptr;
            while ((ent = readdir(dir)) != nullptr) {
                if (std::strncmp(ent->d_name, "event", 5) != 0) continue;
                std::string devBase = std::string("/sys/class/input/") + ent->d_name + "/device";

                // 1. Require physical external USB (0003) or Bluetooth (0005) bus — rejects internal I2C/ACPI touchscreens, Tablet Mode switches & virtual uinput
                std::string bustype;
                {
                    std::ifstream bf(devBase + "/id/bustype");
                    if (!bf || !std::getline(bf, bustype)) continue;
                }
                unsigned long busVal = 0;
                try { busVal = std::stoul(bustype, nullptr, 16); } catch (...) { continue; }
                if (busVal != 0x0003 && busVal != 0x0005) continue;

                // 2. Read device name and reject touchpads / touchscreens / virtual / switches / plain mice & keyboards
                std::string name;
                {
                    std::ifstream nf(devBase + "/name");
                    if (!nf || !std::getline(nf, name)) continue;
                }
                for (char& ch : name) ch = (char)std::tolower((unsigned char)ch);
                if (name.find("touchpad") != std::string::npos ||
                    name.find("trackpad") != std::string::npos ||
                    name.find("touchscreen") != std::string::npos ||
                    name.find("touch screen") != std::string::npos ||
                    name.find("virtual") != std::string::npos ||
                    name.find("tablet mode") != std::string::npos ||
                    name.find("switch") != std::string::npos ||
                    name.find("buttons") != std::string::npos ||
                    name.find("hotkey") != std::string::npos ||
                    name.find("mouse") != std::string::npos ||
                    name.find("keyboard") != std::string::npos) {
                    continue;
                }

                // 3. Verify real kernel evdev stylus capabilities (BTN_TOOL_PEN=320 or BTN_STYLUS=331 + ABS_X=0 & ABS_Y=1)
                bool hasPenCap = hasEvdevCapBit(devBase + "/capabilities/key", 320) ||
                                 hasEvdevCapBit(devBase + "/capabilities/key", 331);
                bool hasAbsXY  = hasEvdevCapBit(devBase + "/capabilities/abs", 0) &&
                                 hasEvdevCapBit(devBase + "/capabilities/abs", 1);
                if (hasPenCap && hasAbsXY) {
                    found = true;
                    break;
                }

                // 4. Fallback for dedicated external USB/BT drawing tablet VIDs exposing ABS_X/Y + ABS_PRESSURE(24)
                std::string vendorHex;
                {
                    std::ifstream vf(devBase + "/id/vendor");
                    if (vf && std::getline(vf, vendorHex)) {
                        unsigned long vid = 0;
                        try { vid = std::stoul(vendorHex, nullptr, 16); } catch (...) { vid = 0; }
                        bool knownVid = (vid == 0x056A || vid == 0x256C || vid == 0x28BD || vid == 0x5543 ||
                                         vid == 0x2FEB || vid == 0x2179 || vid == 0x33F8 || vid == 0x2FBB);
                        if (knownVid && hasAbsXY && hasEvdevCapBit(devBase + "/capabilities/abs", 24)) {
                            found = true;
                            break;
                        }
                    }
                }
            }
            closedir(dir);
        }
        tabletHardwareFound_ = found;
    }

    int currentKPM() const {
        return (int)recentKeyTimes_.size() * 6;
    }

    double lastAnyInputTime() const {
        return std::max(lastKeyActivityTime, std::max(lastMouseMoveTime, lastMouseClickTime));
    }

private:
    struct RawEvt {
        bool isMouseBtn = false;
        bool fromEvdev = false;
        bool isDown = false;
        bool isResetKeys = false;
        int mouseButton = 0;
        PhysicalKey key = PhysicalKey::None;
        uint16_t keycode = 0;
    };

    std::atomic<bool> running_{false};
    std::thread xi2Thread_;
    std::thread evdevThread_;

    std::mutex mu_;
    std::vector<RawEvt> queue_;
    float rawRelX_ = 0.0f;
    float rawRelY_ = 0.0f;
    float evdevRelX_ = 0.0f;
    float evdevRelY_ = 0.0f;
    const bool waylandSession_ = [] {
        const char* session = std::getenv("XDG_SESSION_TYPE");
        if (session && *session) return std::strcmp(session, "wayland") == 0;
        const char* display = std::getenv("WAYLAND_DISPLAY");
        return display && *display;
    }();
    bool cursorPositionExact_ = false;
    std::optional<Pt> localCursor_;
    WaylandCursorTracker waylandCursor_;
    bool hasXCursor_ = false;
    bool newXCursor_ = false;
    Window xCursorWindow_ = 0;
    int rootWidth_ = 0;
    int rootHeight_ = 0;
    float xCursorX_ = 0.0f;
    float xCursorY_ = 0.0f;
    bool cursorInitialized_ = false;
    bool tabletHardwareFound_ = false;
    double lastTabletScanTime_ = -10.0;

    std::unordered_set<PhysicalKey> evdevKeys_;
    std::unordered_set<PhysicalKey> xi2Keys_;
    std::unordered_map<PhysicalKey, double> keyDownTime_;
    double leftBtnDownTime_ = -1.0;
    double rightBtnDownTime_ = -1.0;
    double otherBtnDownTime_ = -1.0;
    std::unordered_set<PhysicalKey> evdevHwKeys_;
    std::unordered_set<PhysicalKey> xi2HwKeys_;
    int evdevHwMouseMask_ = 0;
    int xi2HwMouseMask_ = 0;
    double evdevHwStamp_ = -10.0;
    double xi2HwStamp_ = -10.0;
    bool hasEvdevHwSnapshot_ = false;
    bool hasXi2HwSnapshot_ = false;
    std::deque<double> recentKeyTimes_;

    void pushKey(PhysicalKey k, bool isDown, bool fromEvdev, uint16_t keycode) {
        if (k == PhysicalKey::None) return;
        std::lock_guard<std::mutex> lk(mu_);
        queue_.push_back({ false, fromEvdev, isDown, false, 0, k, keycode });
    }

    void pushMouseBtn(int btn, bool isDown, bool fromEvdev) {
        std::lock_guard<std::mutex> lk(mu_);
        queue_.push_back({ true, fromEvdev, isDown, false, btn, PhysicalKey::None });
    }

    void pushResetKeys() {
        std::lock_guard<std::mutex> lk(mu_);
        queue_.push_back({ false, false, false, true, 0, PhysicalKey::None });
    }

    void setKeyState(PhysicalKey key, bool isDown, bool fromEvdev, uint16_t keycode) {
        bool wasActive = activeKeys.count(key) > 0;
        if (fromEvdev) {
            if (isDown) evdevKeys_.insert(key);
            else { evdevKeys_.erase(key); xi2Keys_.erase(key); }
        } else {
            if (isDown) xi2Keys_.insert(key);
            else { xi2Keys_.erase(key); evdevKeys_.erase(key); }
        }

        activeKeys = evdevKeys_;
        activeKeys.insert(xi2Keys_.begin(), xi2Keys_.end());
        bool isNowActive = activeKeys.count(key) > 0;

        if (!wasActive && isNowActive) {
            pressedOrder.erase(std::remove(pressedOrder.begin(), pressedOrder.end(), key), pressedOrder.end());
            pressedOrder.push_back(key);
            double now = nowSeconds();
            keyDownTime_[key] = now;
            lastKeyActivityTime = now;
            recentKeyTimes_.push_back(now);
            totalKeystrokesToday++;
            if (onKeyDown) onKeyDown(key, keycode);
        } else if (wasActive && !isNowActive) {
            keyDownTime_.erase(key);
            pressedOrder.erase(std::remove(pressedOrder.begin(), pressedOrder.end(), key), pressedOrder.end());
            if (onKeyUp) onKeyUp(key);
        }
    }

    void forceReleaseKey(PhysicalKey key) {
        evdevKeys_.erase(key);
        xi2Keys_.erase(key);
        activeKeys.erase(key);
        keyDownTime_.erase(key);
        pressedOrder.erase(std::remove(pressedOrder.begin(), pressedOrder.end(), key), pressedOrder.end());
        if (onKeyUp) onKeyUp(key);
    }

    void updateMouseButton(int button, bool isDown) {
        bool prev = false;
        if (button == 0) { prev = leftMouseDown; leftMouseDown = isDown; }
        else if (button == 1) { prev = rightMouseDown; rightMouseDown = isDown; }
        else { prev = otherMouseDown; otherMouseDown = isDown; }

        if (prev != isDown) {
            double now = nowSeconds();
            if (button == 0) leftBtnDownTime_ = isDown ? now : -1.0;
            else if (button == 1) rightBtnDownTime_ = isDown ? now : -1.0;
            else otherBtnDownTime_ = isDown ? now : -1.0;
            lastMouseMoveTime = now;
            if (isDown) lastMouseClickTime = now;
            if (onMouseClick) onMouseClick(button, isDown);
        }
    }

    // MARK: - Layer 1: X11 XInput2 (Zero-permission global raw input on X11 / Deepin / UOS!)

    void runXI2Loop() {
        Display* dpy = XOpenDisplay(nullptr);
        if (!dpy) return;

        Window root = DefaultRootWindow(dpy);
        if (waylandSession_) {
            XSelectInput(dpy, root, StructureNotifyMask);
            std::lock_guard<std::mutex> lk(mu_);
            rootWidth_ = DisplayWidth(dpy, DefaultScreen(dpy));
            rootHeight_ = DisplayHeight(dpy, DefaultScreen(dpy));
        }

        int xiOpcode = 0, eventBase = 0, errorBase = 0;
        if (!XQueryExtension(dpy, "XInputExtension", &xiOpcode, &eventBase, &errorBase)) {
            XCloseDisplay(dpy);
            return;
        }

        // Announce XI 2.2: with 2.0 semantics the server stops sending raw events to us while
        // another client (e.g. a fullscreen game) holds a keyboard/pointer grab.
        int major = 2, minor = 2;
        if (XIQueryVersion(dpy, &major, &minor) != Success) {
            XCloseDisplay(dpy);
            return;
        }

        XIEventMask evmask;
        unsigned char mask[XIMaskLen(XI_LASTEVENT)] = {0};
        evmask.deviceid = XIAllMasterDevices;
        evmask.mask_len = sizeof(mask);
        evmask.mask = mask;
        XISetMask(mask, XI_RawKeyPress);
        XISetMask(mask, XI_RawKeyRelease);
        XISetMask(mask, XI_RawButtonPress);
        XISetMask(mask, XI_RawButtonRelease);
        XISetMask(mask, XI_RawMotion);

        XISelectEvents(dpy, root, &evmask, 1);
        XFlush(dpy);
        isXI2Active = true;

        int xfd = ConnectionNumber(dpy);
        double lastPointerQuery = -1.0;
        bool pointerQueryPending = true;
        while (running_) {
            // Only round-trip to the X server for the cursor position when the mouse actually
            // moved (max 60Hz), plus a slow 2Hz refresh. The old unconditional 60Hz XQueryPointer
            // loop added constant load on weak UOS/Kylin machines even with the mouse idle.
            struct pollfd pfd = { xfd, POLLIN, 0 };
            int ret = poll(&pfd, 1, pointerQueryPending ? 16 : 100);

            double nowT = nowSeconds();
            if ((pointerQueryPending && nowT - lastPointerQuery >= 0.016) || nowT - lastPointerQuery > 0.18) {
                Window rRet, cRet;
                int rx = 0, ry = 0, wx = 0, wy = 0;
                unsigned int maskRet = 0;
                if (XQueryPointer(dpy, root, &rRet, &cRet, &rx, &ry, &wx, &wy, &maskRet)) {
                    std::lock_guard<std::mutex> lk(mu_);
                    if (waylandSession_ && cRet != 0 &&
                        (!hasXCursor_ || cRet != xCursorWindow_ || rx != xCursorX_ || ry != xCursorY_)) {
                        newXCursor_ = true;
                        // The absolute sample already includes motion gathered before this point.
                        evdevRelX_ = evdevRelY_ = 0.0f;
                    }
                    hasXCursor_ = true;
                    xCursorWindow_ = cRet;
                    xCursorX_ = (float)rx;
                    xCursorY_ = (float)ry;
                    xi2HwMouseMask_ = ((maskRet & Button1Mask) ? 1 : 0)
                                    | ((maskRet & Button3Mask) ? 2 : 0)
                                    | ((maskRet & Button2Mask) ? 4 : 0);
                }
                if (nowT - lastPointerQuery > 0.18) {
                    char keys[32] = {};
                    XQueryKeymap(dpy, keys);
                    std::unordered_set<PhysicalKey> hw;
                    bool anyHeld = false;
                    for (int kc = 8; kc < 256; ++kc) {
                        if (keys[kc >> 3] & (1 << (kc & 7))) {
                            anyHeld = true;
                            PhysicalKey pk = mapLinuxEvdevKey((uint16_t)(kc - 8));
                            if (pk != PhysicalKey::None) hw.insert(pk);
                        }
                    }
                    {
                        std::lock_guard<std::mutex> lk(mu_);
                        xi2HwKeys_.swap(hw);
                        xi2HwStamp_ = nowT;
                        hasXi2HwSnapshot_ = true;
                    }
                    if (!anyHeld) pushResetKeys();
                }
                lastPointerQuery = nowT;
                pointerQueryPending = false;
            }

            if (ret <= 0 && XPending(dpy) == 0) continue;
            while (XPending(dpy) > 0) {
                XEvent ev;
                XNextEvent(dpy, &ev);
                if (waylandSession_ && ev.type == ConfigureNotify && ev.xconfigure.window == root) {
                    std::lock_guard<std::mutex> lk(mu_);
                    rootWidth_ = ev.xconfigure.width;
                    rootHeight_ = ev.xconfigure.height;
                }
                if (ev.xcookie.type == GenericEvent && ev.xcookie.extension == xiOpcode) {
                    if (XGetEventData(dpy, &ev.xcookie)) {
                        const auto* raw = static_cast<const XIRawEvent*>(ev.xcookie.data);
                        if (ev.xcookie.evtype == XI_RawKeyPress || ev.xcookie.evtype == XI_RawKeyRelease) {
                            int kc = raw->detail;
                            if (kc >= 8) {
                                PhysicalKey pk = mapLinuxEvdevKey((uint16_t)(kc - 8));
                                pushKey(pk, ev.xcookie.evtype == XI_RawKeyPress, false, static_cast<uint16_t>(kc));
                            }
                        } else if (ev.xcookie.evtype == XI_RawButtonPress || ev.xcookie.evtype == XI_RawButtonRelease) {
                            bool down = (ev.xcookie.evtype == XI_RawButtonPress);
                            if (raw->detail == 1) pushMouseBtn(0, down, false);
                            else if (raw->detail == 3) pushMouseBtn(1, down, false);
                            else if (raw->detail == 2) pushMouseBtn(2, down, false);
                        } else if (ev.xcookie.evtype == XI_RawMotion) {
                            pointerQueryPending = true;
                            double* vals = raw->raw_values;
                            float dx = 0.0f, dy = 0.0f;
                            int idx = 0;
                            if (XIMaskIsSet(raw->valuators.mask, 0)) dx = (float)vals[idx++];
                            if (XIMaskIsSet(raw->valuators.mask, 1)) dy = (float)vals[idx++];
                            if (dx != 0.0f || dy != 0.0f) {
                                std::lock_guard<std::mutex> lk(mu_);
                                rawRelX_ += dx;
                                rawRelY_ += dy;
                            }
                        }
                        XFreeEventData(dpy, &ev.xcookie);
                    }
                }
            }
        }

        isXI2Active = false;
        XCloseDisplay(dpy);
    }

    // MARK: - Layer 2: Kernel evdev (/dev/input/event* — Works on Wayland + X11 + Games!)

    static bool hasMappedKeyboardKey(int fd) {
        constexpr size_t keyWords = (KEY_MAX / (8 * sizeof(unsigned long))) + 1;
        unsigned long keyBits[keyWords]{};
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keyBits)), keyBits) < 0) return false;
        for (unsigned code = 0; code <= KEY_MAX; ++code) {
            const bool present = (keyBits[code / (8 * sizeof(unsigned long))] &
                                  (1UL << (code % (8 * sizeof(unsigned long))))) != 0;
            if (present && mapLinuxEvdevKey(static_cast<uint16_t>(code)) != PhysicalKey::None) return true;
        }
        return false;
    }

    static bool hasEvRelativePointer(int fd) {
        unsigned long evBits[(EV_MAX / (8 * sizeof(unsigned long))) + 1] = {0};
        if (ioctl(fd, EVIOCGBIT(0, sizeof(evBits)), evBits) < 0) return false;
        if ((evBits[EV_REL / (8 * sizeof(unsigned long))] &
             (1UL << (EV_REL % (8 * sizeof(unsigned long))))) == 0) return false;

        unsigned long relBits[(REL_MAX / (8 * sizeof(unsigned long))) + 1] = {0};
        if (ioctl(fd, EVIOCGBIT(EV_REL, sizeof(relBits)), relBits) < 0) return false;
        auto hasRel = [&](unsigned bit) {
            return (relBits[bit / (8 * sizeof(unsigned long))] &
                    (1UL << (bit % (8 * sizeof(unsigned long))))) != 0;
        };
        return hasRel(REL_X) && hasRel(REL_Y);
    }

    void runEvdevLoop() {
        struct NodeIdentity {
            dev_t fsDevice = 0;
            ino_t inode = 0;
            dev_t inputDevice = 0;

            bool operator==(const NodeIdentity& other) const {
                return fsDevice == other.fsDevice && inode == other.inode &&
                       inputDevice == other.inputDevice;
            }
        };
        struct EvdevFd {
            std::string path;
            int fd = -1;
            bool hasRelativePointer = false;
            NodeIdentity identity;
        };

        std::vector<EvdevFd> devices;
        std::unordered_map<std::string, NodeIdentity> rejectedNodes;

        auto identityForPath = [](const std::string& path, NodeIdentity& identity) {
            struct stat st{};
            if (stat(path.c_str(), &st) != 0) return false;
            identity = {st.st_dev, st.st_ino, st.st_rdev};
            return true;
        };
        auto updateAvailability = [&]() {
            isEvdevActive = !devices.empty();
            isEvdevPointerActive = std::any_of(devices.begin(), devices.end(),
                [](const EvdevFd& dev) { return dev.hasRelativePointer; });
        };
        auto scanDevices = [&](bool retryRejected) {
            std::vector<std::pair<std::string, NodeIdentity>> discovered;
            DIR* dir = opendir("/dev/input");
            if (!dir) {
                for (const auto& dev : devices) close(dev.fd);
                devices.clear();
                rejectedNodes.clear();
                updateAvailability();
                return;
            }
            struct dirent* ent = nullptr;
            while ((ent = readdir(dir)) != nullptr) {
                if (std::strncmp(ent->d_name, "event", 5) != 0) continue;
                std::string path = std::string("/dev/input/") + ent->d_name;
                NodeIdentity identity;
                if (identityForPath(path, identity)) discovered.push_back({path, identity});
            }
            closedir(dir);
            std::sort(discovered.begin(), discovered.end(),
                [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });

            std::unordered_map<std::string, NodeIdentity> present;
            for (const auto& node : discovered) present.emplace(node.first, node.second);

            devices.erase(std::remove_if(devices.begin(), devices.end(), [&](const EvdevFd& dev) {
                auto it = present.find(dev.path);
                if (it != present.end() && it->second == dev.identity) return false;
                close(dev.fd);
                return true;
            }), devices.end());

            for (auto it = rejectedNodes.begin(); it != rejectedNodes.end();) {
                auto current = present.find(it->first);
                if (retryRejected || current == present.end() || !(current->second == it->second)) {
                    it = rejectedNodes.erase(it);
                } else {
                    ++it;
                }
            }

            for (const auto& node : discovered) {
                const bool alreadyOpen = std::any_of(devices.begin(), devices.end(),
                    [&](const EvdevFd& dev) { return dev.path == node.first; });
                if (alreadyOpen || rejectedNodes.count(node.first)) continue;

                const std::string& path = node.first;
                int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK);
                if (fd >= 0) {
                    const bool pointer = hasEvRelativePointer(fd);
                    // EV_KEY also describes gamepad buttons. Retain only devices that
                    // expose an actual mapped keyboard key or a real relative pointer;
                    // the controller subsystem owns gamepads and should be their sole reader.
                    if (hasMappedKeyboardKey(fd) || pointer) {
                        devices.push_back({path, fd, pointer, node.second});
                    } else {
                        close(fd);
                        rejectedNodes[path] = node.second;
                    }
                } else {
                    // Avoid reopening every inaccessible node twice per second. Retry
                    // periodically in case a desktop ACL changes without a reconnect.
                    rejectedNodes[path] = node.second;
                }
            }
            updateAvailability();
        };

        double lastEvdevSync = -10.0;
        double nextEvdevScan = 0.0;
        double nextRejectedRetry = 0.0;
        while (running_) {
            double nowT = nowSeconds();
            if (nowT >= nextEvdevScan) {
                const bool retryRejected = nowT >= nextRejectedRetry;
                scanDevices(retryRejected);
                nextEvdevScan = nowT + 0.5;
                if (retryRejected) nextRejectedRetry = nowT + 5.0;
            }

            std::vector<struct pollfd> pfds(devices.size());
            for (size_t i = 0; i < devices.size(); ++i) {
                pfds[i] = {devices[i].fd, POLLIN, 0};
            }
            int ret = poll(pfds.data(), pfds.size(), 25);
            nowT = nowSeconds();
            if (nowT - lastEvdevSync > 0.18) {
                lastEvdevSync = nowT;
                std::unordered_set<PhysicalKey> hw;
                int mMask = 0;
                constexpr size_t keyBytes = (KEY_MAX / 8) + 1;
                uint8_t keyBits[keyBytes];
                for (const EvdevFd& dev : devices) {
                    std::memset(keyBits, 0, sizeof(keyBits));
                    if (ioctl(dev.fd, EVIOCGKEY(sizeof(keyBits)), keyBits) < 0) continue;
                    auto isSet = [&](unsigned code) -> bool {
                        return code < KEY_MAX && (keyBits[code >> 3] & (1u << (code & 7))) != 0;
                    };
                    if (isSet(BTN_LEFT)) mMask |= 1;
                    if (isSet(BTN_RIGHT)) mMask |= 2;
                    if (isSet(BTN_MIDDLE)) mMask |= 4;
                    for (size_t b = 0; b < keyBytes; ++b) {
                        uint8_t byteVal = keyBits[b];
                        if (!byteVal) continue;
                        for (int bit = 0; bit < 8; ++bit) {
                            if (!(byteVal & (1u << bit))) continue;
                            uint16_t code = (uint16_t)(b * 8 + (size_t)bit);
                            PhysicalKey pk = mapLinuxEvdevKey(code);
                            if (pk != PhysicalKey::None) hw.insert(pk);
                        }
                    }
                }
                {
                    std::lock_guard<std::mutex> lk(mu_);
                    evdevHwKeys_.swap(hw);
                    evdevHwMouseMask_ = mMask;
                    evdevHwStamp_ = nowT;
                    hasEvdevHwSnapshot_ = true;
                }
            }
            if (ret <= 0) continue;

            std::vector<size_t> disconnected;
            for (size_t i = 0; i < pfds.size(); ++i) {
                if (pfds[i].revents & (POLLERR | POLLHUP | POLLNVAL)) {
                    disconnected.push_back(i);
                    continue;
                }
                if (!(pfds[i].revents & POLLIN)) continue;
                struct input_event ev;
                ssize_t bytesRead = 0;
                while ((bytesRead = read(pfds[i].fd, &ev, sizeof(ev))) == (ssize_t)sizeof(ev)) {
                    if (ev.type == EV_KEY) {
                        if (ev.value == 2) continue; // ignore kernel auto-repeat
                        bool isDown = (ev.value != 0);
                        if (ev.code == BTN_LEFT) pushMouseBtn(0, isDown, true);
                        else if (ev.code == BTN_RIGHT) pushMouseBtn(1, isDown, true);
                        else if (ev.code == BTN_MIDDLE) pushMouseBtn(2, isDown, true);
                        else {
                            PhysicalKey pk = mapLinuxEvdevKey(ev.code);
                            pushKey(pk, isDown, true, static_cast<uint16_t>(ev.code + 8));
                        }
                    } else if (ev.type == EV_REL && devices[i].hasRelativePointer) {
                        std::lock_guard<std::mutex> lk(mu_);
                        if (ev.code == REL_X) evdevRelX_ += (float)ev.value;
                        else if (ev.code == REL_Y) evdevRelY_ += (float)ev.value;
                    }
                }
                if (bytesRead < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
                    disconnected.push_back(i);
                }
            }

            if (!disconnected.empty()) {
                std::sort(disconnected.begin(), disconnected.end());
                disconnected.erase(std::unique(disconnected.begin(), disconnected.end()), disconnected.end());
                for (auto it = disconnected.rbegin(); it != disconnected.rend(); ++it) {
                    close(devices[*it].fd);
                    devices.erase(devices.begin() + static_cast<std::ptrdiff_t>(*it));
                }
                updateAvailability();
                nextEvdevScan = 0.0;
            }
        }

        isEvdevPointerActive = false;
        isEvdevActive = false;
        for (const EvdevFd& dev : devices) close(dev.fd);
    }
};
