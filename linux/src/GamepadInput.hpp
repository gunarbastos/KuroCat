#pragma once

#include "../../shared/Gamepad.hpp"
#include <array>
#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <linux/input.h>
#include <linux/joystick.h>
#include <limits.h>
#include <memory>
#include <set>
#include <sys/ioctl.h>
#include <unistd.h>
#include <vector>

class LinuxGamepadInput {
    struct Candidate {
        std::string node;
        std::string physicalPath;
        int fd = -1;
        bool joy = false;
        bool xboxCodes = false;
        kuropad::Device device;
        kuropad::Activity activity;
        std::array<unsigned char, ABS_CNT> axisMap{};
        std::array<unsigned short, KEY_MAX-BTN_MISC+1> buttonMap{};
        std::array<input_absinfo, ABS_CNT> axes{};
        std::array<bool, ABS_CNT> axisPresent{};
        std::array<bool, KEY_CNT> buttons{};

        ~Candidate() { if (fd >= 0) close(fd); }
        Candidate() = default;
        Candidate(const Candidate&) = delete;
        Candidate& operator=(const Candidate&) = delete;

        int key(unsigned code) const {
            using namespace kuropad;
            switch (code) {
                case BTN_SOUTH: return South;
                case BTN_EAST: return East;
                case BTN_WEST: return xboxCodes ? North : West;
                case BTN_NORTH: return xboxCodes ? West : North;
                case BTN_TL: return LB;
                case BTN_TR: return RB;
                case BTN_TL2: return LT;
                case BTN_TR2: return RT;
                case BTN_THUMBL: return LS;
                case BTN_THUMBR: return RS;
                case BTN_SELECT: return View;
                case BTN_START: return Menu;
                case BTN_DPAD_UP: return Up;
                case BTN_DPAD_DOWN: return Down;
                case BTN_DPAD_LEFT: return Left;
                case BTN_DPAD_RIGHT: return Right;
                default: return -1;
            }
        }

        void snapshot() {
            for (int code=0;code<ABS_CNT;++code) axisPresent[code] = ioctl(fd,EVIOCGABS(code),&axes[code]) >= 0;
            std::array<unsigned char,(KEY_CNT+7)/8> state{};
            if (ioctl(fd,EVIOCGKEY(state.size()),state.data()) >= 0) {
                for (unsigned code=0;code<KEY_CNT;++code) buttons[code] = (state[code/8]&(1u<<(code%8))) != 0;
            }
        }

        bool hasStandardButtons() const {
            if (joy) {
                unsigned char count = 0;
                if (ioctl(fd,JSIOCGBUTTONS,&count) < 0) return false;
                for (unsigned i=0;i<count && i<buttonMap.size();++i) {
                    if (key(buttonMap[i]) >= 0 || buttonMap[i] == KEY_RECORD) return true;
                }
                return false;
            }
            std::array<unsigned char,(KEY_CNT+7)/8> supported{};
            if (ioctl(fd,EVIOCGBIT(EV_KEY,supported.size()),supported.data()) < 0) return false;
            for (unsigned code=BTN_MISC;code<KEY_CNT;++code) {
                if (!(supported[code/8]&(1u<<(code%8)))) continue;
                if (key(code) >= 0 || code == KEY_RECORD) return true;
            }
            return false;
        }

        float normalized(int code, bool trigger = false) const {
            if (!axisPresent[code]) return 0;
            const auto& a = axes[code];
            if (a.maximum <= a.minimum) return 0;
            const auto t = (static_cast<float>(a.value)-a.minimum)/(static_cast<float>(a.maximum)-a.minimum);
            return trigger ? std::clamp(t,0.0f,1.0f) : std::clamp(t*2-1,-1.0f,1.0f);
        }

        void buildInput() {
            using namespace kuropad;
            Input input;
            for (unsigned code=BTN_MISC;code<KEY_CNT;++code) {
                if (!buttons[code]) continue;
                const int mapped = key(code);
                if (mapped >= 0) input.keys |= bit(static_cast<Key>(mapped));
            }
            if (buttons[KEY_RECORD]) input.keys |= bit(View);
            const float hatX = normalized(ABS_HAT0X), hatY = normalized(ABS_HAT0Y);
            if (hatX < -0.5f) input.keys |= bit(Left);
            if (hatX > 0.5f) input.keys |= bit(Right);
            if (hatY < -0.5f) input.keys |= bit(Up);
            if (hatY > 0.5f) input.keys |= bit(Down);
            input.x = normalized(ABS_X); input.y = normalized(ABS_Y);
            const auto rx = normalized(ABS_RX), ry = normalized(ABS_RY);
            if (rx*rx+ry*ry > input.x*input.x+input.y*input.y) { input.x = rx; input.y = ry; }
            const int lt = axisPresent[ABS_BRAKE] ? ABS_BRAKE : ABS_Z;
            const int rt = axisPresent[ABS_GAS] ? ABS_GAS : ABS_RZ;
            if (axisPresent[lt]) { input.lt = normalized(lt,true); input.keys &= ~bit(LT); }
            if (axisPresent[rt]) { input.rt = normalized(rt,true); input.keys &= ~bit(RT); }
            device.input = input;
        }

        bool readInput(std::uint64_t& clock) {
            ssize_t readSize = 0;
            if (joy) {
                js_event event{};
                while ((readSize=read(fd,&event,sizeof(event))) == sizeof(event)) {
                    const auto type = event.type & ~JS_EVENT_INIT;
                    if (type == JS_EVENT_BUTTON && event.number < buttonMap.size() && buttonMap[event.number] < KEY_CNT)
                        buttons[buttonMap[event.number]] = event.value != 0;
                    if (type == JS_EVENT_AXIS && event.number < axisMap.size() && axisMap[event.number] < ABS_CNT) {
                        const auto code = axisMap[event.number];
                        axisPresent[code] = true;
                        axes[code].minimum = -32767;
                        axes[code].maximum = 32767;
                        axes[code].value = event.value;
                    }
                }
            } else {
                input_event event{};
                while ((readSize=read(fd,&event,sizeof(event))) == sizeof(event)) {
                    if (event.type == EV_KEY && event.code < KEY_CNT) buttons[event.code] = event.value != 0;
                    if (event.type == EV_ABS && event.code < ABS_CNT) axes[event.code].value = event.value;
                    if (event.type == EV_SYN && event.code == SYN_DROPPED) snapshot();
                }
            }
            if (readSize >= 0 || (errno != EAGAIN && errno != EINTR)) return false;
            buildInput();
            activity.record(device.input,clock);
            device.activity = activity.order;
            return true;
        }
    };

    std::vector<std::unique_ptr<Candidate>> devices;
    std::string activeNode;
    kuropad::Device noDevice;
    std::uint64_t activityClock = 0;
    bool upstreamSelection = false;
    double nextScan = 0;

    static std::string physicalPath(const std::string& node) {
        char resolved[PATH_MAX]{};
        const std::string path = "/sys/class/input/"+node+"/device";
        return realpath(path.c_str(),resolved) ? resolved : path;
    }

    std::unique_ptr<Candidate> openDevice(const std::string& node, bool isJoy) {
        auto candidate = std::make_unique<Candidate>();
        candidate->node = node;
        candidate->physicalPath = physicalPath(node);
        candidate->fd = open(("/dev/input/"+node).c_str(),O_RDONLY|O_NONBLOCK|O_CLOEXEC);
        if (candidate->fd < 0) return nullptr;
        candidate->joy = isJoy;
        unsigned vendor = 0, product = 0;
        if (candidate->joy) {
            if (ioctl(candidate->fd,JSIOCGAXMAP,candidate->axisMap.data()) < 0 ||
                ioctl(candidate->fd,JSIOCGBTNMAP,candidate->buttonMap.data()) < 0) return nullptr;
            const std::string identity = "/sys/class/input/"+node+"/device/id/";
            std::ifstream(identity+"vendor") >> std::hex >> vendor;
            std::ifstream(identity+"product") >> std::hex >> product;
        } else {
            input_id id{};
            if (ioctl(candidate->fd,EVIOCGID,&id) < 0) return nullptr;
            vendor = id.vendor;
            product = id.product;
            candidate->snapshot();
        }
        char model[128]{};
        if (candidate->joy) ioctl(candidate->fd,JSIOCGNAME(sizeof(model)-1),model);
        else ioctl(candidate->fd,EVIOCGNAME(sizeof(model)-1),model);
        const std::string name(model);
        candidate->xboxCodes = vendor == 0x045e || name.find("Xbox") != std::string::npos ||
                               name.find("X-Box") != std::string::npos;
        if (!upstreamSelection && kuropad::blocked(vendor,product)) return nullptr;
        // Pedals, rudders and spurious receiver interfaces may be tagged as joysticks,
        // but KuroCat's gamepad pose requires at least one standard gamepad button.
        if (!upstreamSelection && !candidate->hasStandardButtons()) return nullptr;
        char identity[96];
        std::snprintf(identity,sizeof(identity),"%04x-%04x-%zx",vendor,product,
                      std::hash<std::string>{}(model));
        candidate->device.id = identity;
        candidate->device.recommendation = kuropad::recommend(vendor);
        candidate->buildInput();
        return candidate;
    }

    static bool joystickEventNode(const std::string& node) {
        std::string devnum;
        if (!(std::ifstream("/sys/class/input/"+node+"/dev") >> devnum)) return false;
        std::ifstream properties("/run/udev/data/c"+devnum);
        std::string property;
        while (std::getline(properties,property)) if (property == "E:ID_INPUT_JOYSTICK=1") return true;
        return false;
    }

    void scan() {
        DIR* dir = opendir("/sys/class/input");
        if (!dir) return;
        std::vector<std::string> evdev, joydev;
        while (const auto* entry = readdir(dir)) {
            std::string node = entry->d_name;
            if (node.rfind("js",0) == 0 && node.size() > 2) joydev.push_back(node);
            else if (node.rfind("event",0) == 0 && joystickEventNode(node)) evdev.push_back(node);
        }
        closedir(dir);
        std::sort(evdev.begin(),evdev.end());
        std::sort(joydev.begin(),joydev.end());
        std::set<std::string> present(evdev.begin(),evdev.end());
        present.insert(joydev.begin(),joydev.end());
        devices.erase(std::remove_if(devices.begin(),devices.end(),[&](const auto& candidate) {
            if (present.count(candidate->node)) return false;
            if (candidate->node == activeNode) activeNode.clear();
            return true;
        }),devices.end());

        std::set<std::string> openedPaths;
        for (const auto& candidate : devices) openedPaths.insert(candidate->physicalPath);
        auto add = [&](const std::string& node, bool joy) {
            if (upstreamSelection && !devices.empty()) return;
            if (std::any_of(devices.begin(),devices.end(),[&](const auto& d) { return d->node == node; })) return;
            const auto path = physicalPath(node);
            if (openedPaths.count(path)) return;
            auto candidate = openDevice(node,joy);
            if (!candidate) return;
            openedPaths.insert(candidate->physicalPath);
            devices.push_back(std::move(candidate));
        };
        for (const auto& node : evdev) add(node,false);
        for (const auto& node : joydev) add(node,true);
    }

    void clear() {
        devices.clear();
        activeNode.clear();
        noDevice = {};
    }

public:
    LinuxGamepadInput() = default;
    LinuxGamepadInput(const LinuxGamepadInput&) = delete;
    LinuxGamepadInput& operator=(const LinuxGamepadInput&) = delete;

    const kuropad::Device& poll(double now, bool enabled, bool upstream = false) {
        if (upstream != upstreamSelection) {
            clear();
            nextScan = 0;
            upstreamSelection = upstream;
        }
        if (!enabled) { clear(); nextScan = 0; return noDevice; }
        if (now >= nextScan && (!upstream || devices.empty())) { nextScan=now+0.6; scan(); }

        for (auto it=devices.begin();it!=devices.end();) {
            if ((*it)->readInput(activityClock)) { ++it; continue; }
            if ((*it)->node == activeNode) activeNode.clear();
            it = devices.erase(it);
            nextScan = 0;
        }
        Candidate* active = nullptr;
        for (const auto& candidate : devices) if (candidate->node == activeNode) active = candidate.get();
        std::uint64_t latest = active ? active->activity.order : 0;
        for (const auto& candidate : devices) {
            if (candidate->activity.order > latest || !active) {
                active = candidate.get();
                latest = candidate->activity.order;
            }
        }
        if (!active) { noDevice = {}; return noDevice; }
        activeNode = active->node;
        return active->device;
    }
};
