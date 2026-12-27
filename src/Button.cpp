#include "Drawing.hpp"
#include "Motion.hpp"

namespace composia::carbon {
void Theme::apply(controls::Button& button, ButtonStyle style) const {
    using namespace detail;
    button.set_tokens(tokens_);
    const bool ghost = style == ButtonStyle::ghost || style == ButtonStyle::dangerGhost;
    // The right-hand space on solid and tertiary buttons is reserved for an optional icon.
    auto label = Label::attach(button, tokens_.fontSize, ghost ? 32.f : 80.f, 40);
    button.set_renderer([&button, label, style, ghost, colors = colors_, contrast = contrast_, dark = dark_,
                         motion = Motion{animations_}, fill = ColorTransition{}, opacity = Transition{}, focus = Transition{}]
        (ScopedSurfaceDraw& draw, const controls::Control& c, State s, const StyleTokens& t) mutable {
        const Paint p{draw, t, s, colors, contrast};
        const auto r = bounds(c);
        const bool active = !s.disabled && (s.hovered || s.pressed);
        const bool outlined = style == ButtonStyle::tertiary || style == ButtonStyle::dangerTertiary;
        auto frame = motion.frame();
        auto ink = colors.textOnColor;
        if (contrast) {
            ink = s.disabled ? t.disabled : active ? t.accentForeground : t.foreground;
            p.fill(r, 0, p.brush(active ? t.accent : t.background));
            p.outline(r, 0, p.brush(ink));
        } else if (s.disabled) {
            // A stale press must not flash when the button is re-enabled.
            fill = {};
            opacity = {};
            focus = {};
            if (outlined) { p.outline(r, 0, p.brush(colors.buttonDisabled)); }
            else if (!ghost) { p.fill(r, 0, p.brush(colors.buttonDisabled)); }
            ink = outlined || ghost ? t.disabled : colors.textOnColorDisabled;
        } else if (style == ButtonStyle::ghost) {
            const float alpha = s.pressed ? (dark ? .4f : .5f) : s.hovered ? (dark ? .16f : .12f) : 0.f;
            p.fill(r, 0, p.brush(0x8d8d8d, opacity.to(frame, alpha, fast01, Curve::entrance)));
            ink = active ? colors.linkHover : colors.link;
        } else {
            const bool secondary = style == ButtonStyle::secondary;
            const bool tertiary = style == ButtonStyle::tertiary;
            const bool danger = style == ButtonStyle::danger || style == ButtonStyle::dangerTertiary ||
                                style == ButtonStyle::dangerGhost;
            const auto base = danger ? colors.danger : secondary ? colors.secondary :
                              tertiary ? colors.tertiary : colors.primary;
            const auto hot = danger ? colors.dangerHover : secondary ? colors.secondaryHover :
                             tertiary ? colors.tertiaryHover : colors.primaryHover;
            const auto down = danger ? colors.dangerActive : secondary ? colors.secondaryActive :
                              tertiary ? colors.tertiaryActive : colors.primaryActive;
            const auto target = s.pressed ? down : s.hovered ? hot : base;
            const auto background = fill.to(frame, target, fast01, Curve::entrance);
            float alpha = 1;
            if (outlined || ghost) {
                const auto edge = danger ? colors.dangerText : colors.tertiary;
                const bool filled = active || (outlined && s.focusVisible);
                ink = filled ? (danger ? colors.textOnColor : colors.textInverse) : edge;
                if (outlined) { p.outline(r, 0, p.brush(edge)); }
                alpha = opacity.to(frame, filled ? 1.f : 0.f, fast01, Curve::entrance);
            }
            p.fill(r, 0, p.brush(background, alpha));
        }
        label->paint(draw, c.name(), t.fontSize, {16, 0, r.width - 32, r.height}, p.brush(ink));
        p.focus_border(r, focus.to(frame, !s.disabled && s.focusVisible ? 1.f : 0.f, fast01, Curve::entrance));
        if (frame.moving) { motion.request([&button] { button.invalidate(); }); }
    });
}
} // namespace composia::carbon
