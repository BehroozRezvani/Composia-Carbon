#include "Drawing.hpp"
#include "Motion.hpp"

namespace composia::carbon {
namespace {
using namespace detail;
enum class Choice { box, radio, track };

void choice(controls::Control& control, const Theme& theme, Choice kind) {
    const float indicator = kind == Choice::track ? 48.f : kind == Choice::radio ? 18.f : 16.f;
    // Four DIPs of room for the keyboard ring, then eight between the indicator and its text.
    const float left = indicator + 12;
    auto label = Label::attach(control, theme.tokens().fontSize, left + 4, 32);
    control.set_renderer([&control, kind, left, colors = theme.colors(), contrast = theme.high_contrast(),
                          label, motion = Motion{theme.animations()}, check = Transition{}]
        (ScopedSurfaceDraw& draw, const controls::Control& c, State s, const StyleTokens& t) mutable {
        const Paint p{draw, t, s, colors, contrast};
        const auto r = bounds(c);
        const float y = r.height / 2;
        const auto ink = s.disabled ? t.disabled : colors.foreground;
        if (kind == Choice::track) {
            auto frame = motion.frame();
            const auto drag = static_cast<const controls::Toggle&>(c).drag_position();
            if (drag) { check = Transition{*drag}; }
            const float amount = drag ? *drag : check.to(frame, s.selected ? 1.f : 0.f, fast01, Curve::exit);
            if (frame.moving) {
                motion.request([&control, left] { control.invalidate({0, 0, left, control.bounds().height}); });
            }
            const Rect track{4, y - 12, 48, 24};
            const auto fill = s.disabled ? colors.buttonDisabled : mix(colors.toggleOff, colors.success, amount);
            auto thumb = s.disabled ? colors.textOnColorDisabled : colors.textOnColor;
            if (contrast) {
                const bool on = amount > .5f;
                thumb = s.disabled ? t.background : on ? t.accentForeground : t.foreground;
                p.fill(track, 12, p.brush(s.disabled ? t.disabled : on ? t.accent : t.background));
                p.outline(track, 12, p.text());
            } else {
                p.fill(track, 12, p.brush(fill));
            }
            p.fill({7 + 24 * amount, y - 9, 18, 18}, 9, p.brush(thumb));
            if (!s.disabled && (s.pressed || s.focused)) { p.focus_border({1, y - 15, 54, 30}, 1, 15); }
        } else if (kind == Choice::radio) {
            p.outline({4, y - 9, 18, 18}, 9, p.brush(ink));
            if (s.selected) { p.fill({9, y - 4, 8, 8}, 4, p.brush(ink)); }
            p.focus({1, y - 12, 24, 24}, 12);
        } else {
            const Rect box{4, y - 8, 16, 16};
            p.outline(box, 2, p.brush(ink));
            if (s.selected) {
                p.fill(box, 2, p.brush(ink));
                const auto tick = p.brush(contrast ? colors.background : colors.textInverse);
                auto* dc = draw.context().get();
                dc->DrawLine({7, y}, {10.5f, y + 3.5f}, tick, 2);
                dc->DrawLine({9.7f, y + 3.5f}, {17, y - 4}, tick, 2);
            }
            p.focus({1, y - 11, 22, 22});
        }
        label->paint(draw, c.name(), t.fontSize, {left, 0, r.width - left - 4, r.height}, p.brush(ink));
    });
}
}

void Theme::apply(controls::Toggle& toggle, ToggleStyle style) const {
    toggle.set_tokens(tokens_);
    const bool track = style == ToggleStyle::toggleSwitch;
    toggle.set_drag_travel(track ? 24.f : 0.f);
    choice(toggle, *this, track ? Choice::track : Choice::box);
}

void Theme::apply(controls::RadioGroup& group) const {
    group.set_tokens(tokens_);
    for (std::size_t i = 0; i < group.children().size(); ++i) {
        choice(group.option(i), *this, Choice::radio);
    }
}
} // namespace composia::carbon
