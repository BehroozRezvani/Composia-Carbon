#include "Drawing.hpp"
#include "Motion.hpp"

#include <composia/Progress.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace composia::carbon {
namespace {
void busy_bar(const detail::Paint& p, layout::Rect r, float elapsed) {
    const float height = std::min(r.height, 8.f);
    const float y = (r.height - height) / 2;
    p.fill({0, y, r.width, height}, 0, p.brush(p.colors.borderSubtle));
    const float start = detail::pulse_start(elapsed);
    const float left = std::clamp(start, 0.f, 1.f);
    const float right = std::clamp(start + .25f, 0.f, 1.f);
    p.fill({r.width * left, y, r.width * (right - left), height}, 0, p.accent());
}

void ring(const detail::Paint& p, layout::Rect r, float fraction, float turns = 0, bool spinning = false) {
    const float diameter = std::min(r.width, r.height);
    if (diameter <= 0) { return; }
    const bool compact = diameter <= 16;
    const float stroke = spinning ? diameter * (compact ? .16f : .1f) : std::min(4.f, diameter / 8);
    const float radius = spinning ? diameter * (compact ? .42f : .44f) : (diameter - stroke) / 2;
    const D2D1_POINT_2F center{r.width / 2, r.height / 2};
    const D2D1_ELLIPSE circle{center, radius, radius};
    auto* dc = p.draw.context().get();
    if (!spinning || compact) { dc->DrawEllipse(circle, p.brush(p.colors.borderSubtle), stroke); }
    if (fraction <= 0) { return; }
    if (fraction >= 1) {
        dc->DrawEllipse(circle, p.accent(), stroke);
        return;
    }
    const auto point = [&](float offset) {
        const float angle = 2 * std::numbers::pi_v<float> * offset;
        return D2D1_POINT_2F{center.x + std::sin(angle) * radius, center.y - std::cos(angle) * radius};
    };
    const auto start = point(turns), end = point(turns + fraction);
    wil::com_ptr<ID2D1Factory> factory;
    dc->GetFactory(factory.put());
    wil::com_ptr<ID2D1PathGeometry> arc;
    THROW_IF_FAILED(factory->CreatePathGeometry(arc.put()));
    wil::com_ptr<ID2D1GeometrySink> sink;
    THROW_IF_FAILED(arc->Open(sink.put()));
    sink->BeginFigure(start, D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddArc({end, {radius, radius}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                  fraction > .5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL});
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    THROW_IF_FAILED(sink->Close());
    dc->DrawGeometry(arc.get(), p.accent(), stroke);
}
}

void Theme::apply(controls::Progress& progress, ProgressStyle style) const {
    progress.set_tokens(tokens_);
    progress.set_label_measure([style](std::wstring_view) {
        return style == ProgressStyle::ring ? layout::Size{32, 32} : layout::Size{0, 8};
    });
    progress.set_renderer([&progress, style, colors = colors_, contrast = contrast_,
                           motion = detail::Motion{animations_}, displayed = detail::Transition{},
                           busyStart = std::optional<detail::Time>{}]
        (ScopedSurfaceDraw& draw, const controls::Control& control, controls::State s, const controls::StyleTokens& t) mutable {
        // Progress is read-only, including under the pointer.
        s.hovered = false;
        const detail::Paint p{draw, t, s, colors, contrast};
        const auto& bar = static_cast<const controls::Progress&>(control);
        const auto r = detail::bounds(bar);
        const auto value = bar.value();
        auto frame = motion.frame();
        if (!value) {
            displayed = {};
            if (frame.enabled && !s.disabled) {
                if (!busyStart) { busyStart = frame.now; }
                const float elapsed = detail::milliseconds(frame.now, *busyStart);
                if (style == ProgressStyle::ring) {
                    // Carbon Loading uses a fixed dash starting at three o'clock.
                    const float length = std::min(r.width, r.height) <= 16 ? .48f * 44 / 42 : .81f;
                    ring(p, r, length, .25f + detail::spinner_turns(elapsed), true);
                } else {
                    busy_bar(p, r, elapsed);
                }
                motion.request([&progress] { progress.invalidate(); });
                return;
            }
            busyStart.reset();
            // A stationary cue makes an unknown value distinct from zero.
            const float d = std::min({4.f, r.width / 5, r.height});
            for (int i = -1; i <= 1; ++i) {
                p.fill({(r.width - d) / 2 + i * d * 2, (r.height - d) / 2, d, d}, d / 2, p.accent());
            }
            return;
        }
        busyStart.reset();
        const float target = static_cast<float>((*value - bar.minimum()) / (bar.maximum() - bar.minimum()));
        const float fraction = displayed.to(frame, target, detail::fast02);
        if (frame.moving) { motion.request([&progress] { progress.invalidate(); }); }
        if (style == ProgressStyle::ring) { ring(p, r, fraction); return; }
        const float height = std::min(r.height, 8.f);
        const float end = r.width * fraction;
        const float y = (r.height - height) / 2;
        p.fill({0, y, r.width, height}, 0, p.brush(colors.borderSubtle));
        p.fill({0, y, end, height}, 0, p.accent());
    });
}

} // namespace composia::carbon
