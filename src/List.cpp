#include "Drawing.hpp"
#include "Motion.hpp"
#include "Rows.hpp"
#include <composia/Picker.hpp>
#include <winrt/Windows.UI.ViewManagement.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace composia::carbon {
namespace {
// Older 0.4 SDKs can only paint above children through the scrollbar.
template<class View>
concept HasOverlay = requires(View& view) { view.set_overlay_renderer({}); };

constexpr bool hasOverlay = HasOverlay<controls::ScrollView>;

template<class View>
void set_focus_renderer(View& view, controls::Control::Renderer paint) {
    if constexpr (HasOverlay<View>) { view.set_overlay_renderer(std::move(paint)); }
    else { view.set_renderer(std::move(paint)); }
}
}

namespace detail {

bool auto_hide_scrollbars() noexcept {
    try { return winrt::Windows::UI::ViewManagement::UISettings{}.AutoHideScrollBars(); }
    catch (const winrt::hresult_error&) { return true; }
}

namespace {
constexpr float rowMargin = 16, checkWidth = 24, treeWidth = 20;
constexpr float shortcutShare = .45f, shortcutGap = 8;

float level_indent(const controls::Items& items, std::size_t index) {
    return items.level ? 16 * static_cast<float>(items.level(index)) : 0;
}

struct Row {
    Label label, shortcut;
    controls::List::Index index;
    ColorTransition background;
    Transition highlight, expansion;
};

void chevron(Paint p, float x, float y, float expanded, Brush ink) {
    auto* dc = p.draw.context().get();
    const float angle = std::numbers::pi_v<float> * expanded / 2;
    const float cosine = std::cos(angle), sine = std::sin(angle);
    const auto point = [&](float dx, float dy) {
        return D2D1_POINT_2F{x + dx * cosine - dy * sine, y + dx * sine + dy * cosine};
    };
    dc->DrawLine(point(-2, -4), point(2, 0), ink, 1.3f);
    dc->DrawLine(point(2, 0), point(-2, 4), ink, 1.3f);
}
}

layout::Size measure_menu(const controls::List& list, float fontSize) {
    // The menu can be repopulated between openings. Only measure text the theme draws.
    const auto& items = list.items();
    Label label;
    layout::Size result{0, std::ceil(32 * fontSize / 14)};
    for (std::size_t i = 0; i < items.count; ++i) {
        if (items.separator && items.separator(i)) { continue; }
        const auto text = label.measure(items.label(i), fontSize);
        float width = text.width;
        float height = text.height;
        if (items.accelerator) {
            if (const auto key = items.accelerator(i); !key.empty()) {
                const auto shortcut = label.measure(key, fontSize);
                // The shortcut gets at most this fraction of the text area.
                width = std::max(width + shortcutGap + shortcut.width, std::ceil(shortcut.width / shortcutShare));
                height = std::max(height, shortcut.height);
            }
        }
        if (items.level || items.expanded) { width += treeWidth + level_indent(items, i); }
        result.width = std::max(result.width, width);
        result.height = std::max(result.height, height + 8);
    }
    result.width += 2 * rowMargin + (items.checked ? checkWidth : 0);
    return result;
}

// Each controller owns its list. Keep at most 32 shaped labels, independent
// of model size. A popup starts with its current selection on every open.
RowPainters rows(const controls::List& list, const Theme& theme, controls::List* view,
                 controls::Picker* picker, std::shared_ptr<PopupRows> popup) {
    // The list can outlive its trigger. Keep the committed value separate from the keyboard preview.
    struct Selection {
        controls::List::Index value;
        Connection changed;
    };
    std::shared_ptr<Selection> committed;
    if (picker) {
        committed = std::make_shared<Selection>();
        committed->value = picker->selected();
        committed->changed = picker->on_selection([&list, weak = std::weak_ptr{committed}](auto) {
            if (auto current = weak.lock()) {
                // An earlier handler may have redirected this selection.
                current->value = list.selected();
                // Preview damage may exclude the previously committed row.
                for (const auto& row : list.children()) { row->invalidate(); }
            }
        });
    }
    auto focus = [colors = theme.colors(), contrast = theme.high_contrast()]
        (ScopedSurfaceDraw& draw, std::size_t, std::wstring_view, layout::Size size, State s, const StyleTokens& t) {
        if (s.focusVisible) { Paint{draw, t, s, colors, contrast}.focus({0, 0, size.width, size.height}); }
    };
    auto row = [&list, view, popup, committed, colors = theme.colors(), contrast = theme.high_contrast(),
                motion = Motion{theme.animations() && (view || popup)}, cache = std::array<Row, 32>{}]
        (ScopedSurfaceDraw& draw, std::size_t i, std::wstring_view text, layout::Size size, State s, const StyleTokens& t) mutable {
        const Paint p{draw, t, s, colors, contrast};
        // Suggestions have no opening callback. Their rows change immediately.
        if (popup && std::exchange(popup->fresh, false)) {
            for (auto& entry : cache) { entry.index.reset(); }
        }
        auto& row = cache[i % cache.size()];
        if (row.index != i || !row.label.matches(text)) {
            row.index = i;
            row.background = {};
            row.highlight = row.expansion = {};
        }
        const bool menu = list.role() == controls::ListRole::menu;
        const bool selected = !menu && (committed ? committed->value == i : s.selected);
        const bool hot = !s.disabled && (s.hovered || s.pressed || (s.selected && !selected));
        auto frame = motion.frame();
        const int duration = view ? fast02 : fast01;
        const float y = size.height / 2;
        const Rect r{0, 0, size.width, size.height};
        const bool highlighted = hot || (selected && !s.disabled);
        const float amount = row.highlight.to(frame, highlighted ? 1.f : 0.f, duration);
        if (contrast) {
            if (highlighted) { p.fill(r, 0, p.brush(t.accent)); }
        } else {
            const auto base = hot ? colors.layerHover : colors.layer;
            const auto chosen = hot ? colors.layerSelectedHover : colors.layerSelected;
            const auto pressed = committed && !menu ? colors.layerSelected : colors.layerActive;
            const auto target = s.pressed && hot ? pressed : selected && !s.disabled ? chosen : base;
            p.fill(r, 0, p.brush(row.background.to(frame, target, duration)));
            if (amount < 1 && i > 0 && !menu) {
                p.fill({16, 0, size.width - 32, 1}, 0, p.brush(colors.borderSubtle, 1 - amount));
            }
        }
        const auto ink = contrast ? p.text(highlighted) : s.disabled || view ? p.text() :
                         p.brush(mix(colors.textSecondary, colors.foreground, amount));
        const auto& items = list.items();
        float left = rowMargin;
        if (items.level || items.expanded) {
            left += level_indent(items, i);
            if (items.expanded) {
                if (auto open = items.expanded(i)) {
                    chevron(p, left + 4, y, row.expansion.to(frame, *open ? 1.f : 0.f), ink);
                }
            }
            left += treeWidth;
        }
        if (frame.moving && !list.children().empty()) {
            // Popup controllers expose a const List. Its content owns the realized
            // rows and can be detached when the menu closes before the next frame.
            motion.request([weak = std::weak_ptr{list.children().front()}] {
                if (auto content = weak.lock()) { content->invalidate(); }
            });
        }
        if (items.checked) {
            if (s.checked) {
                draw.context()->DrawLine({left, y}, {left + 4, y + 4}, ink, 1.5f);
                draw.context()->DrawLine({left + 3, y + 4}, {left + 11, y - 4}, ink, 1.5f);
            }
            left += checkWidth;
        }
        float right = size.width - rowMargin;
        if (committed && !menu && !items.checked) {
            if (committed->value == i) {
                draw.context()->DrawLine({right - 14, y}, {right - 10, y + 4}, ink, 1.5f);
                draw.context()->DrawLine({right - 11, y + 4}, {right - 3, y - 4}, ink, 1.5f);
            }
            right -= 20;
        }
        const float textHeight = size.height;
        if (items.accelerator) {
            const auto key = items.accelerator(i);
            if (!key.empty()) {
                const float width = std::max(0.f, (right - left) * shortcutShare);
                row.shortcut.paint(draw, key, t.fontSize, {right - width, 0, width, textHeight},
                                   contrast || s.disabled || highlighted ? ink : p.brush(colors.textSecondary),
                                   DWRITE_TEXT_ALIGNMENT_TRAILING);
                right -= std::min(width, std::ceil(row.shortcut.width())) + shortcutGap;
            }
        }
        row.label.paint(draw, text, t.fontSize, {left, 0, right - left, textHeight}, ink);
        // A single-selection list can receive keyboard focus before it has
        // a current row. Give it a visible cue without changing selection.
        if (!hasOverlay && view && view->focus_visible() && !view->current() && view->visible_rows().first == i) {
            p.focus_border(r, 1);
        }
    };
    return {std::move(row), std::move(focus)};
}
}

void Theme::apply(controls::ScrollView& view) const {
    auto tokens = tokens_;
    if (contrast_) {
        tokens.background = colors_.background;
        tokens.foreground = colors_.foreground;
    }
    view.set_tokens(tokens);
    const auto focus = [list = dynamic_cast<const controls::List*>(&view)](controls::State state) {
        return state.focusVisible && (!list || (hasOverlay ? !list->current() : !list->items().count));
    };
    if constexpr (hasOverlay) { view.set_renderer({}); }
    set_focus_renderer(view, [&view, colors = colors_, contrast = contrast_, focus, outlined = false]
        (ScopedSurfaceDraw& draw, const controls::Control&, controls::State s, const controls::StyleTokens& t) mutable {
        const bool show = focus(s);
        // Moving to a heading can invalidate just one row. Clear the full cue.
        if (outlined && !show && s.focusVisible) { view.invalidate(); }
        outlined = show;
        if (show && (!view.scrollbar() || view.scroll_limit() <= 0)) {
            detail::Paint{draw, t, s, colors, contrast}.focus(detail::bounds(view));
        }
    });
    view.set_scrollbar_renderer([&owner = view, colors = colors_, contrast = contrast_, focus,
                                 autoHide = detail::auto_hide_scrollbars(),
                                 motion = detail::Motion{animations_ && !contrast_},
                                 width = detail::Transition{}, opacity = detail::Transition{},
                                 offset = std::optional<double>{}, wasActive = false, lastActive = detail::Time{}]
        (ScopedSurfaceDraw& draw, const controls::ScrollView& view, const controls::ScrollView::Scrollbar& bar,
         const controls::StyleTokens& t) mutable {
        const detail::Paint p{draw, t, view.state(), colors, contrast};
        auto frame = motion.frame();
        const bool wide = bar.hovered || bar.dragging;
        const bool vertical = bar.track.height > bar.track.width;
        const bool active = wide || view.hovered();
        // Start the hold when the pointer leaves, even after a long idle hover.
        if (wasActive || (offset && *offset != view.scroll_offset())) { lastActive = frame.now; }
        wasActive = active;
        offset = view.scroll_offset();
        const float hold = 900 - detail::milliseconds(frame.now, lastActive);
        const float alpha = opacity.to(frame, !autoHide || active || hold > 0 || !frame.enabled ? 1.f : 0.f);
        const float expand = width.to(frame, wide ? 1.f : 0.f);
        const float thickness = 2 + 4 * expand;
        const auto resize = [&](layout::Rect r) {
            // Grow toward the content and leave the pointer target to ScrollView.
            if (vertical) { r.x += r.width - thickness; r.width = thickness; }
            else { r.y += r.height - thickness; r.height = thickness; }
            return r;
        };
        if (frame.moving || (autoHide && frame.enabled && !active && hold > 0)) {
            motion.request([&owner, vertical] {
                const auto b = owner.bounds();
                owner.invalidate(vertical ? layout::Rect{b.width - 9, 0, 9, b.height}
                                          : layout::Rect{0, b.height - 9, b.width, 9});
            }, frame.moving ? 16 : static_cast<int>(std::ceil(hold)));
        }
        // Paint the cue under the thumb so it still shows the scroll position.
        if (focus(p.state)) { p.focus(detail::bounds(view)); }
        if (alpha <= 0) { return; }
        if (expand > 0) {
            p.fill(resize(bar.track), 0, contrast ? p.brush(t.background) : p.brush(colors.foreground, .04f * alpha * expand));
        }
        const auto ink = contrast ? p.text() : p.state.disabled ? p.brush(t.disabled, alpha)
                                                              : p.brush(colors.foreground, (bar.dragging ? .8f : .48f) * alpha);
        p.fill(resize(bar.thumb), 0, ink);
    });
}

void Theme::apply(controls::List& list) const {
    apply(static_cast<controls::ScrollView&>(list));
    detail::set_rows(list, detail::rows(list, *this, &list));
    list.set_separator_renderer([colors = colors_, contrast = contrast_]
        (ScopedSurfaceDraw& draw, std::size_t, layout::Size size, const controls::StyleTokens& t) {
        const detail::Paint p{draw, t, {}, colors, contrast};
        p.fill({16, std::floor(size.height / 2), size.width - 32, 1}, 0, p.brush(colors.borderSubtle));
    });
}

} // namespace composia::carbon
