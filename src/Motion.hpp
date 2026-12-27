#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>

namespace composia::carbon::detail {

using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;
inline constexpr int fast01 = 70, fast02 = 110;

struct Frame {
    Time now;
    bool enabled;
    bool moving{};
};

// Carbon productive motion. Durations are in milliseconds.
enum class Curve { standard, entrance, exit };
float ease(float progress, Curve curve);
float milliseconds(Time now, Time start);

// Leading edge in track widths and rotation in turns since becoming busy.
float pulse_start(float elapsed);
float spinner_turns(float elapsed);

// The first paint shows the current value. Retargeting starts at the current
// point on the old curve, including when input reverses before the next paint.
class Transition {
public:
    Transition() = default;
    explicit Transition(float initial) : target_(initial), initialized_(true) {}
    float to(Frame&, float target, int duration = fast02, Curve = Curve::standard);
    float sample(Time) const;
private:
    Time start_{};
    float from_{}, target_{};
    int duration_{};
    bool initialized_{};
    Curve curve_{};
};

// Retarget directly between resting, hovered and pressed colors, including
// a pointer press before the hover animation finishes.
class ColorTransition {
public:
    std::uint32_t to(Frame&, std::uint32_t target, int duration, Curve = Curve::standard);
private:
    std::uint32_t from_{}, target_{};
    bool initialized_{};
    Transition amount_{1};
};

// Each renderer owns its pending repaint. A frame must be requested again from
// the next paint, so a clipped or detached control cannot run a background loop.
class Motion {
public:
    explicit Motion(bool enabled) : enabled_(enabled) {}
    [[nodiscard]] Frame frame() const { return {Clock::now(), enabled_}; }
    void request(std::function<void()> repaint, int delay = 16);
private:
    struct Pending;
    std::shared_ptr<Pending> pending_;
    bool enabled_;
};

} // namespace composia::carbon::detail
