#include "Drawing.hpp"
#include "Motion.hpp"
#include <composia/ElementAccessibility.hpp>
#include <algorithm>

namespace composia::carbon {
namespace {
using namespace detail;

Rect along(bool vertical, float start, float center, float length, float thickness) {
    return vertical ? Rect{center - thickness / 2, start, thickness, length}
                    : Rect{start, center - thickness / 2, length, thickness};
}
}

void Theme::apply(controls::Slider& slider) const {
    slider.set_tokens(tokens_);
    slider.set_label_measure([](std::wstring_view) { return layout::Size{24, 24}; });
    slider.set_renderer([&slider, vertical = slider.axis() == layout::Axis::vertical,
                         colors = colors_, contrast = contrast_, motion = Motion{animations_},
                         expansion = Transition{}, interaction = Transition{}, outline = Transition{}]
        (ScopedSurfaceDraw& draw, const controls::Control& c, State s, const StyleTokens& t) mutable {
        const Paint p{draw, t, s, colors, contrast};
        const auto r = bounds(c);
        const auto& range = std::get<ElementAccessibility::RangeValue>(c.accessibility()->value);
        const double span = range.maximum - range.minimum;
        const float value = span > 0 ? float((range.value - range.minimum) / span) : 0;
        const float length = vertical ? r.height : r.width;
        const float center = (vertical ? r.width : r.height) / 2;
        const float inset = std::min(length / 2, 12.f);
        const float at = std::clamp((vertical ? 1 - value : value) * length, inset, length - inset);
        const float start = std::min(8.f, inset);
        auto frame = motion.frame();
        const bool active = !s.disabled && (s.pressed || s.focused);
        // The control reports hover for its full hit area. Only focus and press color the fill.
        const auto amount = expansion.to(frame, active || (s.hovered && !s.disabled) ? 1.f : 0.f);
        const auto color = interaction.to(frame, active ? 1.f : 0.f);
        const auto ring = outline.to(frame, active && !s.pressed ? 1.f : 0.f);
        const auto track = s.disabled && contrast ? t.disabled : colors.borderSubtle;
        const auto ink = s.disabled ? t.disabled : mix(colors.foreground, t.accent, color);
        const auto filled = contrast && !s.disabled ? t.accent : ink;
        p.fill(along(vertical, start, center, length - start * 2, 2), 0, p.brush(track));
        p.fill(along(vertical, vertical ? at : start, center, (vertical ? length - at : at) - start, 2), 0, p.brush(filled));
        const float radius = std::min({7 + 3 * amount, inset, center});
        const auto thumb = along(vertical, at - radius, center, radius * 2, radius * 2);
        p.fill(thumb, radius, p.brush(ink));
        if (contrast) { p.outline(thumb, radius, p.brush(colors.background)); }
        if (ring > 0 && radius > 2) {
            const auto inner = along(vertical, at - radius + 2, center, 2 * radius - 4, 2 * radius - 4);
            p.outline(inner, radius - 2, p.brush(contrast ? t.accentForeground : colors.layer, ring));
        }
        if (frame.moving) {
            // The focused track changes color from its origin to the thumb.
            motion.request([&slider, vertical, length, center] {
                slider.invalidate(along(vertical, 0, center, length, 24));
            });
        }
    });
}

void Theme::apply(controls::Splitter& splitter) const {
    splitter.set_tokens(tokens_);
    splitter.set_renderer([vertical = splitter.axis() == layout::Axis::horizontal, colors = colors_, contrast = contrast_]
        (ScopedSurfaceDraw& draw, const controls::Control& c, State s, const StyleTokens& t) {
        const Paint p{draw, t, s, colors, contrast};
        const auto r = bounds(c);
        const bool active = !s.disabled && (s.hovered || s.pressed);
        const float center = (vertical ? r.width : r.height) / 2;
        const auto color = active ? p.accent() : s.disabled ? p.text() : p.brush(colors.borderSubtle);
        p.fill(along(vertical, 0, center, vertical ? r.height : r.width, active ? 3 : 1), 0, color);
        p.focus(r);
    });
}

} // namespace composia::carbon
