#include "Motion.hpp"
#include "Drawing.hpp"
#include <composia/Composition.hpp>
#include <winrt/Windows.System.h>
#include <algorithm>
#include <cmath>
#include <utility>

namespace composia::carbon::detail {

float milliseconds(Time now, Time start) {
    return std::chrono::duration<float, std::milli>(now - start).count();
}

float pulse_start(float elapsed) {
    // Carbon moves a quarter-width pulse linearly for 80% of each 1.4 s cycle.
    const float phase = std::fmod(elapsed, 1400.f);
    return -.25f + 1.3f * std::min(1.f, phase / 1120);
}

float spinner_turns(float elapsed) {
    return std::fmod(elapsed, 690.f) / 690;
}

float ease(float progress, Curve curve) {
    if (progress <= 0) { return 0; }
    if (progress >= 1) { return 1; }
    const float x1 = curve == Curve::entrance ? 0.f : .2f;
    const float x2 = curve == Curve::exit ? 1.f : .38f;
    float lo = 0, hi = 1;
    for (int i = 0; i < 14; ++i) {
        const float t = (lo + hi) / 2, u = 1 - t;
        const float x = 3 * t * u * (u * x1 + t * x2) + t * t * t;
        if (x < progress) { lo = t; } else { hi = t; }
    }
    const float t = (lo + hi) / 2;
    return t * t * (2.7f - 1.7f * t);
}

float Transition::sample(Time now) const {
    if (!duration_) { return target_; }
    const float progress = milliseconds(now, start_) / duration_;
    return std::lerp(from_, target_, ease(progress, curve_));
}

float Transition::to(Frame& frame, float target, int duration, Curve curve) {
    if (!initialized_ || !frame.enabled || duration <= 0) {
        *this = Transition{target};
    } else if (target != target_) {
        from_ = sample(frame.now);
        curve_ = curve;
        target_ = target;
        start_ = frame.now;
        duration_ = from_ == target ? 0 : duration;
    }
    if (duration_ && milliseconds(frame.now, start_) >= duration_) { duration_ = 0; }
    frame.moving |= duration_ != 0;
    return sample(frame.now);
}

std::uint32_t ColorTransition::to(Frame& frame, std::uint32_t target, int duration, Curve curve) {
    if (!initialized_ || !frame.enabled) {
        initialized_ = true;
        from_ = target_ = target;
        amount_ = Transition{1};
    } else if (target != target_) {
        from_ = mix(from_, target_, amount_.sample(frame.now));
        target_ = target;
        amount_ = Transition{from_ == target ? 1.f : 0.f};
    }
    const float amount = amount_.to(frame, 1, duration, curve);
    return amount == 1 ? target_ : mix(from_, target_, amount);
}

// Direct2D controls share one surface and have no individual Composition visual.
// Only one UI-thread wake can be pending per renderer, even during a paint retry.
struct Motion::Pending {
    winrt::Windows::System::DispatcherQueueTimer timer{nullptr};
    std::function<void()> paint;
    Time due{};
    ~Pending() {
        try { if (timer && paint) { timer.Stop(); } } catch (...) { LOG_CAUGHT_EXCEPTION(); }
    }
};

void Motion::request(std::function<void()> repaint, int delay) {
    if (!enabled_) { return; }
    if (!pending_) {
        auto queue = winrt::Windows::System::DispatcherQueue::GetForCurrentThread();
        if (!queue) { return; }
        auto pending = std::make_shared<Pending>();
        pending->timer = queue.CreateTimer();
        pending->timer.IsRepeating(false);
        pending->timer.Tick([weak = std::weak_ptr{pending}](const auto&, const auto&) noexcept {
            auto state = weak.lock();
            if (!state) { return; }
            auto paint = std::exchange(state->paint, {});
            try { if (paint) { paint(); } } catch (...) { LOG_CAUGHT_EXCEPTION(); }
        });
        pending_ = std::move(pending);
    }
    const auto interval = std::chrono::milliseconds{delay};
    const auto due = Clock::now() + interval;
    const bool earlier = !pending_->paint || due < pending_->due;
    pending_->paint = std::move(repaint);
    if (!earlier) { return; }
    pending_->due = due;
    pending_->timer.Interval(interval);
    pending_->timer.Start();
}

} // namespace composia::carbon::detail
