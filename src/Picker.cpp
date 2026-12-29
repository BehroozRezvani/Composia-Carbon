#include "Drawing.hpp"
#include "Motion.hpp"
#include "Rows.hpp"
#include <composia/Picker.hpp>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace composia::carbon {
namespace {
using namespace detail;

StyleTokens menu_tokens(const Theme& theme) {
    auto t = theme.tokens();
    t.background = theme.colors().layer;
    t.foreground = theme.colors().foreground;
    t.border = theme.colors().borderSubtle;
    return t;
}
}

void Theme::apply(controls::Picker& picker) const {
    const bool menu = picker.popup().role() == controls::ListRole::menu;
    picker.set_tokens(tokens_);
    auto label = menu ? Label::attach(picker, tokens_.fontSize, 64, 40)
                      : std::make_shared<Label>();
    if (!menu) {
        // The name is visible only while the selection is empty. Keep the
        // subscription for exactly as long as this measurement is installed.
        auto changed = std::make_shared<Connection>(picker.on_selection([&picker](auto) {
            picker.invalidate_measure();
        }));
        picker.set_label_measure([&picker, changed, label, font = tokens_.fontSize](std::wstring_view text) {
            const float placeholder = picker.selected() ? 0.f : label->measure(text, font).width + 64;
            return layout::Size{std::max(112 * font / 14, placeholder),
                                std::max(40.f, std::ceil(font * 20 / 14) + 12)};
        });
    }
    picker.set_renderer([&picker, label, menu, colors = colors_, contrast = contrast_,
                         motion = Motion{animations_}, fill = ColorTransition{}, arrow = Transition{}, focus = Transition{}]
        (ScopedSurfaceDraw& draw, const controls::Control& c, State s, const StyleTokens& t) mutable {
        const auto r = bounds(c);
        const bool selected = !menu && picker.selected().has_value();
        const Paint p{draw, t, s, colors, contrast};
        auto f = motion.frame();
        const bool open = picker.expanded();
        const bool hot = !s.disabled && (s.hovered || s.pressed);
        if (s.disabled) { f.enabled = false; }
        const float turn = arrow.to(f, open ? 1.f : 0.f, menu ? fast02 : fast01);
        auto ink = p.text();
        if (contrast) {
            ink = p.text(hot);
            p.fill(r, 0, p.brush(hot ? t.accent : t.background));
            p.outline(r, 0, ink);
        } else if (menu) {
            const auto base = s.pressed ? colors.primaryActive : hot ? colors.primaryHover : colors.primary;
            const auto inkColor = fill.to(f, base, fast01, Curve::entrance);
            p.fill(r, 0, p.brush(s.disabled ? colors.buttonDisabled : inkColor));
            ink = p.brush(s.disabled ? colors.textOnColorDisabled : colors.textOnColor);
        } else {
            p.fill(r, 0, p.brush(fill.to(f, hot && !open ? colors.layerHover : colors.field, fast01)));
            if (!s.disabled) {
                p.fill({0, r.height - 1, r.width, 1}, 0, p.brush(open ? colors.borderSubtle : colors.borderStrong));
            }
        }
        const auto labelInk = s.disabled || contrast || menu || selected ? ink : p.brush(colors.textHelper);
        label->paint(draw, selected ? picker.selected_text() : c.name(), t.fontSize,
                     {16, 0, r.width - 64, r.height}, labelInk);
        const float angle = std::numbers::pi_v<float> * turn;
        const float cosine = std::cos(angle), sine = std::sin(angle);
        const auto point = [&](float x, float y) {
            return D2D1_POINT_2F{r.width - 24 + x * cosine - y * sine, r.height / 2 + x * sine + y * cosine};
        };
        draw.context()->DrawLine(point(-5, -2.5f), point(.5f, 2.5f), ink, 1.5f);
        draw.context()->DrawLine(point(-.5f, 2.5f), point(5, -2.5f), ink, 1.5f);
        if (menu) {
            const bool visible = !s.disabled && s.focusVisible;
            p.focus_border(r, focus.to(f, visible ? 1.f : 0.f, fast01, Curve::entrance));
        } else if (s.focused && !s.disabled && (!open || contrast)) {
            p.outline(r, 0, p.brush(contrast ? t.foreground : t.focus), 2);
        }
        if (f.moving) { motion.request([&picker] { picker.invalidate(); }); }
    });

    const auto t = menu_tokens(*this);
    picker.set_popup_tokens(t);
    picker.set_popup_renderer({});
    auto popup = std::make_shared<PopupRows>();
    set_rows(picker, rows(picker.popup(), *this, nullptr, &picker, popup));
    picker.set_popup_presentation({
        .minimumRowHeight = (menu ? 32 : 40) * t.fontSize / 14,
        .padding = 1,
        .paintHost = [t, colors = colors_, contrast = contrast_, popup, first = true]
            (ScopedSurfaceDraw& draw, layout::Size size) mutable {
            // PopupHost copies the frame painter once per presentation.
            if (first) { popup->fresh = true; first = false; }
            const Paint p{draw, t, {}, colors, contrast};
            Rect r{0, 0, size.width, size.height};
            p.fill(r, t.radius, p.brush(t.background));
            p.outline(r, 0, p.brush(t.border));
        },
        .prepareWindow = [t, popup](PopupWindow& window) {
            popup->fresh = true;
            window.set_background(t.background);
            (void)window.set_backdrop(Window::Backdrop::none);
            const auto corners = DWMWCP_DONOTROUND;
            (void)DwmSetWindowAttribute(window.hwnd(), DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
            const COLORREF border = RGB(t.border >> 16, t.border >> 8, t.border);
            (void)DwmSetWindowAttribute(window.hwnd(), DWMWA_BORDER_COLOR, &border, sizeof(border));
        },
        .verticalPadding = menu ? 3.f : 0.f // The frame already reserves one DIP.
    });
}

void Theme::apply(controls::ContextMenu& menu) const {
    const auto palette = menu_tokens(*this);
    menu.set_tokens(palette);
    []([[maybe_unused]] auto& target, [[maybe_unused]] float fontSize) {
        if constexpr (requires { target.set_measure({}); }) {
            target.set_measure([fontSize](const controls::List& list) { return measure_menu(list, fontSize); });
        }
    }(menu, palette.fontSize);
    menu.set_vertical_padding(4);
    auto popup = std::make_shared<PopupRows>();
    popup->closed = menu.on_closed([weak = std::weak_ptr{popup}](auto) {
        if (auto state = weak.lock()) { state->fresh = true; }
    });
    set_rows(menu, rows(menu.list(), *this, nullptr, nullptr, popup));
}

void Theme::apply(controls::AutoSuggest& suggestions) const {
    suggestions.set_tokens(menu_tokens(*this));
    suggestions.set_vertical_padding(0);
    set_rows(suggestions, rows(suggestions.popup(), *this));
}
} // namespace composia::carbon
