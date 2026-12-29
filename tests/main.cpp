#include <composia/Carbon.hpp>
#include "../src/Motion.hpp"
#include "../src/Rows.hpp"
#include <composia/Application.hpp>
#include <composia/ElementAccessibility.hpp>
#include <composia/ScopedSurfaceDraw.hpp>
#include <composia/TextBox.hpp>
#include <composia/Picker.hpp>
#include <composia/Progress.hpp>
#include <composia/Panel.hpp>
#include <composia/ElementWindow.hpp>
#include <composia/Text.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string_view>
#include <vector>

using namespace composia;
namespace ui = composia::controls;
using carbon::Theme;

namespace {
void require(bool condition, const char* message) {
    if (!condition) { throw std::runtime_error(message); }
}

// Read a patch of device pixels starting at a DIP position on the Composition atlas.
std::vector<std::uint32_t> pixels(Application& app, ElementTree& tree, float x, float y,
                                  UINT width, UINT height, UINT dpi = 96) {
    using namespace winrt::Windows::Graphics::DirectX;
    const auto& graphics = app.graphics();
    auto surface = graphics.composition_device().CreateDrawingSurface({512, 512},
        DirectXPixelFormat::B8G8R8A8UIntNormalized, DirectXAlphaMode::Premultiplied);
    tree.update_layout();
    ScopedSurfaceDraw draw{surface, graphics, dpi};
    tree.paint(draw);
    auto* dc = draw.context().get();
    wil::com_ptr<ID2D1Bitmap1> copy;
    const auto properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        dc->GetPixelFormat());
    THROW_IF_FAILED(dc->CreateBitmap({width, height}, nullptr, 0, properties, copy.put()));
    const auto offset = draw.update_offset();
    const UINT32 left = offset.x + static_cast<UINT32>(x * dpi / 96);
    const UINT32 top = offset.y + static_cast<UINT32>(y * dpi / 96);
    const D2D1_RECT_U source{left, top, left + width, top + height};
    // CopyFromRenderTarget requires an empty clip stack. Restore the surface clip before finish.
    dc->PopAxisAlignedClip();
    const HRESULT copied = copy->CopyFromRenderTarget(nullptr, dc, &source);
    dc->PushAxisAlignedClip(draw.update_bounds(), D2D1_ANTIALIAS_MODE_ALIASED);
    THROW_IF_FAILED(copied);
    draw.finish();
    std::vector<std::uint32_t> result(width * height);
    D2D1_MAPPED_RECT data;
    THROW_IF_FAILED(copy->Map(D2D1_MAP_OPTIONS_READ, &data));
    for (UINT row = 0; row < height; ++row) {
        for (UINT col = 0; col < width; ++col) {
            const auto* b = data.bits + row * data.pitch + 4 * col;
            result[row * width + col] = (b[2] << 16) | (b[1] << 8) | b[0];
        }
    }
    THROW_IF_FAILED(copy->Unmap());
    return result;
}

std::uint32_t pixel(Application& app, ElementTree& tree, float x, float y, UINT dpi = 96) {
    return pixels(app, tree, x, y, 1, 1, dpi).front();
}

void motion() {
    using namespace carbon::detail;
    using namespace std::chrono_literals;
    require(!Theme{Appearance{.animations = false}}.animations(), "Ignored the system motion preference");
    // At Bezier parameter 1/2 the three curves have different x values but
    // the same y (productive motion's second control point has height 0.9).
    require(std::abs(ease(.3425f, Curve::standard) - .4625f) < .001f &&
            std::abs(ease(.2675f, Curve::entrance) - .4625f) < .001f &&
            std::abs(ease(.575f, Curve::exit) - .4625f) < .001f, "Productive easing");
    Transition t;
    Frame first{Time{}, true};
    require(t.to(first, 0) == 0 && !first.moving, "An initial state started an animation");
    require(t.to(first, 1) == 0 && first.moving, "The first frame skipped the starting state");
    Frame mid{first.now + 40ms, true};
    const auto value = t.to(mid, 1);
    require(value > 0 && value < 1 && t.to(mid, 0) == value, "Reversing changed the displayed value");
    Frame end{mid.now + 1s, true};
    require(t.to(end, 0) == 0 && !end.moving, "The transition did not finish");
    t.to(end, 1);
    Frame reduced{end.now + 5ms, false};
    require(t.to(reduced, 1) == 1 && !reduced.moving, "Disabling animations left a transition running");
    Frame start{Time{}, true};
    Transition travel{0};
    ColorTransition fill;
    fill.to(start, 0, fast01);
    fill.to(start, 0xffffff, fast01, Curve::entrance);
    travel.to(start, 1, fast02);
    Frame quick{start.now + 70ms, true};
    require(fill.to(quick, 0xffffff, fast01) == 0xffffff && !quick.moving &&
            travel.to(quick, 1) < 1 && quick.moving, "Wrong fast durations");
    Frame settled{start.now + 110ms, true};
    require(travel.to(settled, 1) == 1 && !settled.moving, "Fast 02 did not settle");
}

// Pump the desktop dispatcher until a renderer damages the tree. A missing tick
// fails on the deadline, independent of the machine's frame rate.
void next_frame(ElementTree& tree) {
    const auto deadline = GetTickCount64() + 3000;
    while (!tree.take_dirty_bounds()) {
        require(GetTickCount64() < deadline, "An animation did not request another frame");
        MsgWaitForMultipleObjectsEx(0, nullptr, 30, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
}

// Check the first and last frames without assuming how many paints fit in
// the transition, or that the GPU can draw a frame in under 70 ms.
void expect_transition(ElementTree& tree, auto sample, std::uint32_t from, std::uint32_t to) {
    (void)tree.take_dirty_bounds();
    require(sample() == from && from != to, "Transition skipped its starting color");
    const auto deadline = GetTickCount64() + 3000;
    do {
        next_frame(tree);
        require(GetTickCount64() < deadline, "Transition did not reach the expected color");
    } while (sample() != to);
}

void motion_lifetime() {
    using carbon::detail::Motion;
    auto target = std::make_shared<Element>();
    ElementTree tree(target);
    tree.set_viewport({50, 50});
    (void)tree.take_dirty_bounds();
    bool stale{};
    for (int i = 0; i < 100; ++i) {
        Motion abandoned{true};
        abandoned.request([&] { stale = true; }, 1);
    }
    Motion reduced{false};
    reduced.request([&] { stale = true; }, 1);
    Motion live{true};
    int paints{};
    live.request([&] { stale = true; }, 500);
    live.request([&] { ++paints; target->invalidate(); });
    next_frame(tree);
    require(!stale && paints == 1, "A cancelled or superseded repaint ran");
}

void buttons(Application& app) {
    using namespace carbon;
    require(ColorScheme::white().background == 0xffffff && ColorScheme::gray10().background == 0xf4f4f4 &&
            ColorScheme::gray90().background == 0x262626 && ColorScheme::gray100().background == 0x161616,
            "Carbon neutral backgrounds");
    for (bool dark : {false, true}) {
        const Theme theme{Appearance{.dark = dark, .animations = false}};
        const auto colors = theme.colors();
        auto button = std::make_shared<ui::Button>(L"Accept", [] {});
        ElementTree tree(button);
        tree.set_viewport({180, 40});
        tree.set_background(colors.background);
        theme.apply(*button);
        require(pixel(app, tree, 8, 20, 144) == colors.primary && button->desired_size().height == 40,
                "Primary button at 150% DPI");
        require(pixel(app, tree, 0, 0) == colors.primary, "Carbon buttons should have square corners");
        tree.pointer({PointerEvent::Kind::move, {50, 18}});
        const auto hover = pixel(app, tree, 8, 20);
        require(hover == colors.primaryHover, "No hover feedback");
        tree.pointer({PointerEvent::Kind::down, {50, 18}, PointerEvent::Button::left});
        require(pixel(app, tree, 8, 20) == colors.primaryActive, "No pressed feedback");
        tree.pointer({PointerEvent::Kind::up, {50, 18}, PointerEvent::Button::left});
        tree.pointer_leave();
        theme.apply(*button, ButtonStyle::secondary);
        require(pixel(app, tree, 8, 20) == colors.secondary, "Secondary fill");
        theme.apply(*button, ButtonStyle::tertiary);
        require(pixel(app, tree, 0, 20) == colors.tertiary && pixel(app, tree, 8, 20) == colors.background,
                "Tertiary border or interior");
        for (auto style : {ButtonStyle::ghost, ButtonStyle::dangerGhost}) {
            theme.apply(*button, style);
            require(pixel(app, tree, 8, 20) == colors.background, "Ghost filled at rest");
            tree.pointer({PointerEvent::Kind::move, {50, 18}});
            const auto over = pixel(app, tree, 8, 20);
            require(over != colors.background, "Missing ghost hover");
            tree.pointer({PointerEvent::Kind::down, {50, 18}, PointerEvent::Button::left});
            require(pixel(app, tree, 8, 20) != over, "Ghost press duplicated hover");
            tree.pointer({PointerEvent::Kind::up, {50, 18}, PointerEvent::Button::left});
            tree.pointer_leave();
        }
        theme.apply(*button, ButtonStyle::dangerTertiary);
        require(pixel(app, tree, 0, 20) != colors.background && pixel(app, tree, 8, 20) == colors.background,
                "Danger tertiary border or interior");
        theme.apply(*button, ButtonStyle::danger);
        require(pixel(app, tree, 8, 20) == colors.danger, "Danger fill");
        button->set_enabled(false);
        require(pixel(app, tree, 8, 20) == colors.buttonDisabled, "Disabled button still appears active");
    }
    auto palette = ColorScheme::white();
    palette.primary = 0x175be0;
    auto button = std::make_shared<ui::Button>(L"Save", [] {});
    ElementTree tree(button);
    tree.set_viewport({160, 40});
    Theme{Appearance{}, palette}.apply(*button);
    require(pixel(app, tree, 9, 18) == palette.primary, "Custom palette did not outlive Theme");
    const auto fill = [&] { return pixel(app, tree, 8, 18); };
    tree.pointer({PointerEvent::Kind::move, {50, 18}});
    expect_transition(tree, fill, palette.primary, palette.primaryHover);
    tree.pointer({PointerEvent::Kind::down, {50, 18}, PointerEvent::Button::left});
    expect_transition(tree, fill, palette.primaryHover, palette.primaryActive);
    button->set_enabled(false);
    require(fill() == palette.buttonDisabled, "Disabled pressed button");
    tree.pointer({PointerEvent::Kind::up, {50, 18}, PointerEvent::Button::left});
    tree.pointer_leave();
    button->set_enabled(true);
    require(fill() == palette.primary, "Re-enabling replayed a stale press");
    const Appearance contrast{.highContrast = true, .colors = {.window = 0x010203, .windowText = 0xffffff,
        .buttonFace = 0x152030, .buttonText = 0xffffff, .highlight = 0x008080, .highlightText = 0xffffff}};
    Theme{contrast, palette}.apply(*button, ButtonStyle::danger);
    require(pixel(app, tree, 12, 18) == contrast.colors.buttonFace, "Contrast colors lost to custom colors");
}

void keyboard_focus(Application& app) {
    const Theme theme{Appearance{.highContrast = true, .colors = {.window = 0, .windowText = 0xffffff,
        .buttonFace = 0xffffff, .buttonText = 0, .highlight = 0x003399, .highlightText = 0xffffff}}};
    const auto check = [&](const auto& control) {
        ElementWindow window(app, L"Focus", 200, 90, control);
        theme.apply(window);
        auto& tree = window.elements();
        tree.set_viewport({180, 40});
        const auto idle = pixels(app, tree, 0, 0, 140, 9);
        tree.focus(control.get());
        SendMessageW(window.hwnd(), WM_KEYDOWN, VK_SHIFT, 0);
        require(control->focus_visible() && pixels(app, tree, 0, 0, 140, 9) != idle,
                "High contrast focus is invisible");
        if constexpr (requires { control->set_overlay_renderer({}); }) {
            if (control->scroll_limit() == 0) { return; }
            control->set_scrollbar(false);
            require(pixels(app, tree, 0, 0, 140, 9) != idle, "Hiding the scrollbar hid the focus ring");
            control->set_scrollbar(true);
            tree.set_viewport({180, 400});
            require(pixels(app, tree, 0, 0, 140, 9) != idle && control->scroll_limit() == 0,
                    "The focus ring disappeared when the content fit");
            tree.focus(nullptr);
            require(pixels(app, tree, 0, 0, 140, 9) == idle, "The scroll view kept its focus ring after losing focus");
            if constexpr (requires { control->current(); }) {
                tree.focus(control.get());
                (void)pixels(app, tree, 0, 0, 140, 9);
                (void)tree.take_dirty_bounds();
                tree.key({VK_DOWN, true});
                (void)pixels(app, tree, 0, 0, 140, 9);
                const auto damage = tree.take_dirty_bounds();
                require(control->current() && damage && damage->height >= control->bounds().height,
                        "Navigating to a row left part of the viewport outline behind");
            }
        }
    };
    check(std::make_shared<ui::Button>(L"Save", [] {}));
    check(std::make_shared<ui::Dropdown>(L"Choose", ui::Items::strings({L"Blue"})));
    check(std::make_shared<ui::Menu>(L"Edit", ui::Items::strings({L"Copy"})));
    auto list = std::make_shared<ui::List>(L"Open", ui::Items::strings({L"Document"}), 40, 40);
    check(list);
    require(!list->selected(), "Keyboard focus selected a list item");
    check(std::make_shared<ui::List>(L"Empty", ui::Items::strings({}), 40, 40));

    auto view = std::make_shared<ui::ScrollView>(L"Page");
    auto page = std::make_shared<Panel>([](ScopedSurfaceDraw& draw, layout::Size size) {
        draw.context()->FillRectangle({0, 0, size.width, size.height}, draw.solid_brush(0x404040));
    });
    page->set_preferred_size({180, 100});
    view->set_content(page);
    check(view);

    auto cards = ui::Items::strings({L"One", L"Two", L"Three"});
    cards.content = [](std::size_t) {
        return std::make_shared<Panel>([](ScopedSurfaceDraw& draw, layout::Size size) {
            draw.context()->FillRectangle({0, 0, size.width, size.height}, draw.solid_brush(0x404040));
        });
    };
    [&](const auto& list) {
        if constexpr (requires { list->set_overlay_renderer({}); }) { check(list); }
    }(std::make_shared<ui::List>(L"Cards", cards, 40, 40));
}

void choices(Application& app) {
    using Kind = PointerEvent::Kind;
    const Theme theme{Appearance{.animations = false}};
    const auto colors = theme.colors();
    auto box = std::make_shared<ui::Toggle>(L"Notifications");
    ElementTree tree(box);
    tree.set_viewport({200, 32});
    tree.set_background(colors.background);
    theme.apply(*box);
    const auto unchecked = pixels(app, tree, 2, 8, 15, 16);
    require(pixel(app, tree, 4, 8) != colors.foreground && pixel(app, tree, 10, 8) == colors.foreground,
            "Checkbox corners should be rounded");
    tree.focus(box.get());
    tree.key({VK_SPACE, true});
    tree.key({VK_SPACE, false});
    require(box->checked() && pixels(app, tree, 2, 8, 15, 16) != unchecked, "Keyboard checkbox selection");
    theme.apply(*box, carbon::ToggleStyle::toggleSwitch);
    require(pixel(app, tree, 16, 16) == colors.success && pixel(app, tree, 40, 16) == colors.textOnColor,
            "Switch track or thumb");
    constexpr float on = 40, off = 16;
    const auto send = [&](Kind kind, float x) {
        tree.pointer({kind, {x, 16}, PointerEvent::Button::left});
    };
    int changes{};
    auto changed = box->on_change([&](bool) { ++changes; });
    tree.focus(nullptr);
    box->set_focus_on_press(false);
    send(Kind::down, on);
    require(!box->focused() && pixel(app, tree, 24, 1) == colors.focus, "Pressed switch did not draw its focus ring");
    box->set_focus_on_press(true);
    tree.focus(box.get());
    send(Kind::move, off);
    require(box->drag_position() == 0 && box->accessibility()->toggle->on && changes == 0 &&
            pixel(app, tree, off, 16) == colors.textOnColor, "Switch drag preview or committed value");
    tree.key({VK_ESCAPE, true});
    send(Kind::up, off);
    require(box->checked() && !box->drag_position() && changes == 0, "Escape did not cancel");
    send(Kind::down, on);
    send(Kind::move, off);
    send(Kind::up, off);
    require(!box->checked() && changes == 1 && pixel(app, tree, on, 16) == colors.toggleOff,
            "Switch release did not commit once");
    tree.pointer_leave();
    const auto enabled = pixels(app, tree, 0, 4, 52, 24);
    box->set_enabled(false);
    require(pixels(app, tree, 0, 4, 52, 24) != enabled, "Disabled switch looks enabled");
    box->set_enabled(true);
    theme.apply(*box);
    send(Kind::down, off);
    send(Kind::move, on);
    require(!box->drag_position(), "Checkbox kept the switch gesture");
    send(Kind::up, on);

    const Theme animated{Appearance{}};
    box->set_checked(false);
    animated.apply(*box, carbon::ToggleStyle::toggleSwitch);
    const auto track = [&] { return pixel(app, tree, on, 16); };
    require(track() == colors.toggleOff, "Switch initial position");
    box->set_checked(true);
    expect_transition(tree, track, colors.toggleOff, colors.textOnColor);
    animated.apply(*box);
    require(pixel(app, tree, 7, 11) == colors.foreground, "Checkbox initial fill");
    box->set_checked(false);
    require(pixel(app, tree, 7, 11) == colors.background, "Checkbox should change without easing");

    auto group = std::make_shared<ui::RadioGroup>(L"Sort", std::vector<std::wstring>{L"Date", L"Size"});
    animated.apply(*group);
    ElementTree radios(group);
    radios.set_viewport({180, 80});
    radios.update_layout();
    radios.focus(group.get());
    (void)pixel(app, radios, 13, 16);
    radios.key({VK_DOWN, true});
    const auto r = group->option(1).viewport_bounds();
    require(group->selected() == 1 && pixel(app, radios, 13, r.y + r.height / 2) == colors.foreground,
            "Keyboard radio selection");
}

void slider_contrast(Application& app) {
    const Theme theme{Appearance{.highContrast = true, .colors = {.window = 0xffffff, .windowText = 0x37006e,
        .highlight = 0x37006e, .highlightText = 0xffffff}}};
    auto slider = std::make_shared<ui::Slider>(L"Gain", 0, 100, 50);
    theme.apply(*slider);
    ElementTree tree(slider);
    tree.set_viewport({180, 36});
    tree.focus(slider.get());
    require(pixel(app, tree, 90, 18) == 0x37006e && pixel(app, tree, 90, 10) > 0xcccccc,
            "The slider focus ring disappeared against the highlight");
}

void ranges(Application& app) {
    const Theme theme{Appearance{.dark = true, .animations = false}};
    const auto colors = theme.colors();
    for (auto axis : {layout::Axis::horizontal, layout::Axis::vertical}) {
        const bool vertical = axis == layout::Axis::vertical;
        auto slider = std::make_shared<ui::Slider>(L"Gain", -50, 50, 25, 1, 10, axis);
        theme.apply(*slider);
        ElementTree tree(slider);
        tree.set_background(colors.background);
        tree.set_viewport(vertical ? layout::Size{40, 200} : layout::Size{200, 40});
        auto sample = [&](float along, float across) {
            return pixel(app, tree, vertical ? across : along, vertical ? along : across);
        };
        const float pos = vertical ? 50.f : 150.f;
        require(sample(pos, 16) == colors.foreground && sample(vertical ? 140.f : 60.f, 20) == colors.foreground,
                "Thumb or wrong end of slider filled");
        for (auto x : {60.f, 170.f}) {
            require(sample(x, 18) == colors.background && sample(x, 19) != colors.background &&
                    sample(x, 20) != colors.background && sample(x, 21) == colors.background,
                    "The slider track and fill should be two DIPs thick");
        }
        require(sample(pos, 12) == colors.background, "Thumb enlarged at rest");
        const layout::Point center = vertical ? layout::Point{20, pos} : layout::Point{pos, 20};
        tree.pointer({PointerEvent::Kind::move, center});
        require(sample(pos, 12) == colors.foreground && sample(pos, 20) == colors.foreground,
                "Hover should enlarge the thumb without changing its color");
        tree.pointer({PointerEvent::Kind::down, center, PointerEvent::Button::left});
        require(sample(pos, 20) == colors.interactive, "Pressed slider color");
        tree.pointer({PointerEvent::Kind::up, center, PointerEvent::Button::left});
        tree.pointer_leave();
        tree.focus(nullptr);
        slider->set_value(vertical ? 50 : -50);
        require(sample(12, 16) == colors.foreground && sample(pos, 16) == colors.background,
                "Clipped endpoint or stale thumb");
        slider->set_value(25);
        slider->set_enabled(false);
        require(sample(vertical ? 30.f : 170.f, 20) == colors.borderSubtle &&
                sample(vertical ? 140.f : 60.f, 20) != colors.borderSubtle, "Disabled slider lost its value");
        slider->set_enabled(true);
        Theme{Appearance{.dark = true}}.apply(*slider);
        const auto thumb = [&] { return sample(pos, 20); };
        require(thumb() == colors.foreground, "Unfocused thumb color");
        tree.focus(slider.get());
        expect_transition(tree, thumb, colors.foreground, colors.interactive);

        auto splitter = std::make_shared<ui::Splitter>(L"Divider", 0, 200, 100, axis);
        theme.apply(*splitter);
        ElementTree panes(splitter);
        panes.set_viewport(vertical ? layout::Size{200, 9} : layout::Size{9, 200});
        const auto idle = pixels(app, panes, 0, 0, 9, 9);
        panes.pointer({PointerEvent::Kind::move, {4, 4}});
        require(pixels(app, panes, 0, 0, 9, 9) != idle, "No divider feedback");
    }
}

void pump(int delay) {
    auto clock = std::make_shared<Element>();
    ElementTree signals(clock);
    signals.set_viewport({1, 1});
    (void)signals.take_dirty_bounds();
    carbon::detail::Motion wake{true};
    wake.request([&] { clock->invalidate(); }, delay);
    next_frame(signals);
}

void progress(Application& app) {
    using namespace carbon::detail;
    require(pulse_start(0) == -.25f && std::abs(pulse_start(560) - .4f) < .001f &&
            pulse_start(1120) > 1 && pulse_start(1300) == pulse_start(1120) &&
            pulse_start(1400) == pulse_start(0), "Indeterminate bar travel or hold");
    require(spinner_turns(345) == .5f && spinner_turns(690) == 0, "Loading rotation rate");
    auto bar = std::make_shared<ui::Progress>(L"Copy", 20, 80, 50);
    ElementTree tree(bar);
    tree.set_viewport({100, 60});
    Theme{Appearance{}}.apply(*bar, carbon::ProgressStyle::ring);
    tree.update_layout();
    require(bar->desired_size().height == 32, "A default ring needs room for the full circle");
    Theme{Appearance{}}.apply(*bar);
    tree.update_layout();
    require(bar->desired_size().height == 8, "A bar kept the ring height");
    tree.set_viewport({100, 12});
    const Theme look{Appearance{.dark = true, .animations = false}};
    const auto ink = look.colors().interactive;
    look.apply(*bar);
    require(pixel(app, tree, 25, 6) == ink && pixel(app, tree, 70, 6) == look.colors().borderSubtle &&
            pixel(app, tree, 99, 6) == look.colors().borderSubtle, "Progress fill or track");
    Theme{Appearance{.dark = true}}.apply(*bar);
    const auto track = [&] { return pixel(app, tree, 75, 6); };
    require(track() == look.colors().borderSubtle, "Initial progress");
    bar->set_value(80);
    expect_transition(tree, track, look.colors().borderSubtle, ink);
    bar->set_value(50);
    tree.set_viewport({40, 40});
    look.apply(*bar, carbon::ProgressStyle::ring);
    require(pixel(app, tree, 38, 20) == ink && pixel(app, tree, 2, 20) != ink, "Ring range or direction");
    bar->set_value(std::nullopt);
    require(pixel(app, tree, 20, 20) == ink, "Stationary busy cue");
    for (auto style : {carbon::ProgressStyle::bar, carbon::ProgressStyle::ring}) {
        Theme{Appearance{.dark = true}}.apply(*bar, style);
        (void)tree.take_dirty_bounds();
        pixel(app, tree, 20, 2);
        next_frame(tree);
        bar->set_enabled(false);
        pixel(app, tree, 20, 20);
        (void)tree.take_dirty_bounds();
        pump(64);
        require(!tree.take_dirty_bounds(), "Disabled busy progress kept requesting frames");
        bar->set_enabled(true);
        (void)tree.take_dirty_bounds();
        pixel(app, tree, 20, 2);
        next_frame(tree);
    }
    bar->set_value(20);
    require(pixel(app, tree, 20, 2) != ink, "Busy motion ran into an empty ring");
}

void switch_preview(Application& app) {
    const Appearance hc{.highContrast = true, .colors = {.buttonFace = 0x202020, .buttonText = 0xffffff,
        .highlight = 0x006080, .highlightText = 0xffff00}};
    auto toggle = std::make_shared<ui::Toggle>(L"Sync");
    Theme{hc}.apply(*toggle, carbon::ToggleStyle::toggleSwitch);
    ElementTree tree(toggle);
    tree.set_viewport({160, 40});
    tree.pointer({PointerEvent::Kind::down, {16, 20}, PointerEvent::Button::left});
    tree.pointer({PointerEvent::Kind::move, {40, 20}, PointerEvent::Button::left});
    require(!toggle->checked() && pixel(app, tree, 16, 20) == hc.colors.highlight &&
            pixel(app, tree, 40, 20) == hc.colors.highlightText, "Switch colors lagged behind the drag");
    tree.key({VK_ESCAPE, true});
    tree.pointer({PointerEvent::Kind::up, {40, 20}, PointerEvent::Button::left});
    require(!toggle->checked() && pixel(app, tree, 40, 20) == hc.colors.buttonFace,
            "Cancelling the drag left the switch highlighted");
}

void disabled_rich_text(Application& app) {
    [&]<class Options>(Options options) {
        if constexpr (requires { options.richText; }) {
            options.richText = true;
            auto box = std::make_shared<TextBox>(options);
            box->set_rtf(R"({\rtf1\ansi{\colortbl;\red255\green0\blue0;}\cf1\fs36\b WWW})");
            Theme{Appearance{.dark = true}}.apply(*box);
            ElementTree tree(box);
            tree.set_viewport({220, 72});
            const auto ink = [&] {
                const auto patch = pixels(app, tree, 6, 6, 180, 60);
                return *std::max_element(patch.begin(), patch.end());
            };
            const auto enabled = ink();
            box->set_enabled(false);
            const auto dim = ink();
            require((dim >> 16) > (dim & 255) + 30 && (dim >> 16) < (enabled >> 16),
                    "Disabling rich text should dim the red text without recoloring it");
            Theme{Appearance{.highContrast = true, .colors = {.grayText = 0x00ff00}}}.apply(*box);
            const auto contrast = ink();
            require((contrast >> 16) > 220 && (contrast & 255) < 60, "High contrast hid the rich text");
        }
    }(TextBox::Options{});
}

void editing(Application& app) {
    TextBox::Options options{.name = L"Name", .maxLength = 16, .placeholder = L"Type a name"};
    auto box = std::make_shared<TextBox>(options, L"London");
    box->select(1, 3);
    const Theme theme{Appearance{.dark = true}};
    const auto colors = theme.colors();
    theme.apply(*box);
    require(box->text() == L"London" && box->selection().start == 1 && box->selection().end == 3 &&
            box->options().maxLength == 16, "Styling replaced the editor state");
    ElementTree tree(box);
    tree.set_viewport({200, 72});
    tree.set_background(colors.background);
    require(pixel(app, tree, 150, 65) == colors.field && pixel(app, tree, 100, 0) == colors.field &&
            pixel(app, tree, 100, 71) == colors.borderStrong, "Field fill or baseline");
    box->set_read_only(true);
    require(pixel(app, tree, 150, 65) == colors.background && pixel(app, tree, 100, 71) == colors.borderSubtle,
            "Read-only field still looked editable");
    box->set_read_only(false);
    require(pixel(app, tree, 150, 65) == colors.field && pixel(app, tree, 100, 71) == colors.borderStrong,
            "Editable field did not regain its fill and baseline");
    tree.focus(box.get());
    expect_transition(tree, [&] { return pixel(app, tree, 100, 1); }, colors.field, colors.focus);
    require(pixel(app, tree, 100, 71) == colors.focus, "The focus outline is missing");
    box->set_enabled(false);
    require(pixel(app, tree, 100, 71) == colors.field, "Disabled field kept a baseline");
    box->set_text(L"");
    require(box->options().placeholder == options.placeholder && box->text().empty(), "Hint became a value");
}

void scrollbars(Application& app) {
    for (auto axis : {layout::Axis::vertical, layout::Axis::horizontal}) {
        const bool vertical = axis == layout::Axis::vertical;
        auto view = std::make_shared<ui::ScrollView>(L"Files", axis, 100);
        auto content = std::make_shared<Element>();
        content->set_preferred_size({400, 400});
        view->set_content(content);
        Theme{Appearance{}}.apply(*view);
        ElementTree tree(view);
        tree.set_background(0xffffff);
        tree.set_viewport({100, 100});
        auto thumb = [&](float across) { return pixel(app, tree, vertical ? across : 10, vertical ? 10 : across); };
        const bool autoHide = carbon::detail::auto_hide_scrollbars();
        require((thumb(97) == 0xffffff) == autoHide, "The idle scrollbar ignored the Windows preference");
        tree.pointer({PointerEvent::Kind::move, vertical ? layout::Point{96, 10} : layout::Point{10, 96}});
        (void)tree.take_dirty_bounds();
        require(thumb(94) == 0xffffff, "The scrollbar expanded in a single frame");
        const auto deadline = GetTickCount64() + 3000;
        do {
            next_frame(tree);
            require(GetTickCount64() < deadline, "Scrollbar did not expand");
        } while (thumb(94) == 0xffffff);
        if (vertical && autoHide) {
            // Hold the pointer still longer than the hide delay, without any paints.
            Theme{Appearance{}}.apply(*view);
            require(thumb(97) != 0xffffff, "The hovered scrollbar disappeared");
            pump(950);
            tree.pointer_leave();
            thumb(97);
            pump(250);
            require(thumb(97) != 0xffffff, "The fade started before the hold after leaving");
            const auto limit = GetTickCount64() + 3000;
            do {
                next_frame(tree);
                require(GetTickCount64() < limit, "The idle scrollbar did not fade");
            } while (thumb(97) != 0xffffff);
            // An eight-bit pixel can round to white before the curve reaches zero.
            // Finish the transition, then verify a settled paint asks for no more frames.
            pump(carbon::detail::fast02);
            require(thumb(97) == 0xffffff, "The scrollbar returned without input");
            (void)tree.take_dirty_bounds();
            pump(64);
            require(!tree.take_dirty_bounds(), "An idle scrollbar kept scheduling repaint");
        }
        tree.pointer_leave();
        Theme{Appearance{.animations = false}}.apply(*view);
        require(thumb(94) == 0xffffff && thumb(97) != 0xffffff, "Reduced motion hid the thin scrollbar");
    }
}

void popup_row_focus(Application& app, const Theme& theme, const ui::Items& items) {
    auto field = std::make_shared<ui::Dropdown>(L"City", items);
    field->set_selected(0);
    auto stack = std::make_shared<Element>(ElementLayout{ElementLayout::Kind::stack});
    stack->add(field);
    ElementWindow window(app, L"Popup", 180, 230, std::make_shared<ui::PopupHost>(stack));
    theme.apply(*field);
    auto& tree = window.elements();
    tree.set_viewport({180, 230});
    tree.update_layout();
    tree.focus(field.get());
    SendMessageW(window.hwnd(), WM_KEYDOWN, VK_SHIFT, 0);
    require(field->open(), "Dropdown did not open");
    const auto& popup = field->popup();
    auto check = [&](std::size_t current) {
        tree.update_layout();
        require(popup.current() == current, "Wrong current row");
        const auto b = popup.viewport_bounds();
        for (UINT dpi : {96u, 192u}) {
            for (std::size_t i : {0u, 1u}) {
                const auto y = b.y + popup.row_bounds(i).y;
                const auto edge = pixel(app, tree, b.x + 70, y, dpi);
                require(edge == (i == current ? 0xffffffu : 0x404040u),
                        "The popup focus cue did not follow the current row over opaque content");
            }
        }
    };
    check(0);
    SendMessageW(window.hwnd(), WM_KEYDOWN, VK_DOWN, 0);
    check(1);
    SendMessageW(window.hwnd(), WM_KEYDOWN, VK_ESCAPE, 0);
    require(!field->expanded() && field->selected() == 0, "Escape committed the preview");
}

void dropdown_size(Application&) {
    auto measure = [](const wchar_t* name, float scale) {
        auto field = std::make_shared<ui::Dropdown>(name, ui::Items::strings({L"Small"}));
        field->set_selected(0);
        field->set_preferred_size({120, 32});
        Theme{Appearance{.textScale = scale}}.apply(*field);
        ElementTree tree(field);
        tree.set_viewport({800, 200});
        tree.update_layout();
        const auto selected = field->desired_size();
        if (*name) {
            field->set_selected({});
            tree.update_layout();
            require(field->desired_size().width > selected.width, "Clearing the selection clipped the placeholder");
            field->set_selected(0);
            tree.update_layout();
            require(field->desired_size().width == selected.width, "The hidden placeholder kept its width");
            field->set_items(ui::Items::strings({L"Large"}));
            tree.update_layout();
            require(field->desired_size().width > selected.width, "Replacing items clipped the placeholder");
        }
        return selected;
    };
    constexpr auto name = L"Choose the document typography";
    const auto normal = measure(name, 1);
    const auto large = measure(L"", 2.25f);
    require(large.width > normal.width, "The minimum dropdown width ignored text scaling");
    require(normal.width == 120 && large.width == measure(name, 2.25f).width,
            "An accessible name widened the selected field");
    require(large.height > normal.height && large.height >= 48,
            "A dropdown without a name clipped its scaled selection");
}

void row_focus(Application& app) {
    const Theme theme{Appearance{.highContrast = true, .colors = {.window = 0, .windowText = 0xffffff,
        .buttonFace = 0, .buttonText = 0xffffff, .highlight = 0x003399, .highlightText = 0xffffff}}};
    auto items = ui::Items::strings({L"London", L"Paris"});
    items.content = [](std::size_t) {
        return std::make_shared<Panel>([](ScopedSurfaceDraw& draw, layout::Size size) {
            draw.context()->FillRectangle({0, 0, size.width, size.height}, draw.solid_brush(0x404040));
        });
    };
    [&](const auto& list) {
        ElementWindow window(app, L"Rows", 200, 100, list);
        theme.apply(window);
        auto& tree = window.elements();
        tree.set_viewport({180, 96});
        tree.focus(list.get());
        SendMessageW(window.hwnd(), WM_KEYDOWN, VK_HOME, 0);
        require(list->focus_visible() && list->current() == 0, "The first row did not become current");
        if constexpr (requires { list->set_row_renderer({}, {}); }) {
            require(pixel(app, tree, 70, 0) == 0xffffff && pixel(app, tree, 70, 20) == 0x404040,
                    "Opaque content covered the current row's focus ring");
            SendMessageW(window.hwnd(), WM_KEYDOWN, VK_DOWN, 0);
            require(list->current() == 1 && pixel(app, tree, 70, 0) == 0x404040 &&
                    pixel(app, tree, 70, 40) == 0xffffff, "The focus ring did not follow the current row");
            popup_row_focus(app, theme, items);
            list->set_row_renderer({});
            require(pixel(app, tree, 70, 40) == 0x404040, "Replacing the row renderer kept the theme's focus ring");
            theme.apply(*list);
        }
        list->set_items(ui::Items::strings({L"London"}));
        SendMessageW(window.hwnd(), WM_KEYDOWN, VK_HOME, 0);
        require(pixel(app, tree, 70, 0) == 0xffffff, "A row without content lost its focus ring");
    }(std::make_shared<ui::List>(L"Cities", items, 40, 96));
}

void rows(Application& app) {
    const Theme theme{Appearance{.animations = false}};
    auto list = std::make_shared<ui::List>(L"Cities",
        ui::Items{10000, [](std::size_t i) { return std::to_wstring(i); }}, 48, 144);
    list->select(0);
    theme.apply(*list);
    ElementTree tree(list);
    tree.set_viewport({240, 144});
    tree.set_background(theme.colors().background);
    require(pixel(app, tree, 120, 24) == theme.colors().layerSelected &&
            list->realized_count() < 10, "Selection fill or virtualization");
    tree.pointer({PointerEvent::Kind::move, {16, 72}});
    require(pixel(app, tree, 120, 72) == theme.colors().layerHover, "List hover");
    tree.pointer_leave();
    list->set_items(ui::Items::strings({L"London", L"Prague"}));
    list->select(1);
    require(pixel(app, tree, 120, 72) == theme.colors().layerSelected, "Selection after replacing rows");
    Theme{Appearance{.highContrast = true, .colors = {.window = 0x111111, .windowText = 0xffffff,
        .buttonFace = 0xffffff, .buttonText = 0, .highlight = 0x006600, .highlightText = 0xffffff}}}.apply(*list);
    tree.set_background(0x111111);
    const auto label = pixels(app, tree, 8, 6, 100, 36);
    require(*std::max_element(label.begin(), label.end()) > 0xaaaaaa && pixel(app, tree, 120, 72) == 0x006600,
            "Contrast list label or highlight");
    theme.apply(*list);
    app.graphics().recreate();
    require(pixel(app, tree, 120, 72) == theme.colors().layerSelected, "Selection after device loss");
    Theme{Appearance{}}.apply(*list);
    const auto row = [&] { return pixel(app, tree, 120, 24); };
    require(row() == theme.colors().layer, "First row should start at rest");
    tree.pointer({PointerEvent::Kind::move, {16, 24}});
    expect_transition(tree, row, theme.colors().layer, theme.colors().layerHover);
}

void popups(Application& app) {
    const Theme theme{Appearance{.dark = true, .animations = false}};
    const auto colors = theme.colors();
    auto picker = std::make_shared<ui::Dropdown>(L"Theme", ui::Items::strings({L"System", L"Light", L"Dark"}));
    theme.apply(*picker);
    auto panel = std::make_shared<Element>(ElementLayout{ElementLayout::Kind::stack});
    panel->add(picker);
    ElementTree tree(std::make_shared<ui::PopupHost>(panel));
    tree.set_viewport({200, 260});
    tree.set_background(colors.background);
    tree.update_layout();
    const auto field = picker->viewport_bounds();
    require(field.height >= 40 && pixel(app, tree, 120, field.height - 1) == colors.borderStrong,
            "Dropdown height or baseline");
    const auto checked = [&](int i) {
        const auto bounds = picker->popup().viewport_bounds();
        const auto mark = pixels(app, tree, bounds.x + bounds.width - 32, bounds.y + 40 * i + 14, 16, 12);
        return *std::max_element(mark.begin(), mark.end()) > 0xaaaaaa;
    };
    require(picker->open() && !checked(0), "Missing dropdown or check mark on uncommitted row");
    const auto option = picker->popup().viewport_bounds().y + 60;
    tree.pointer({PointerEvent::Kind::down, {48, option}, PointerEvent::Button::left});
    require(pixel(app, tree, 116, option) == colors.layerSelected, "Pressed option did not use the selection color");
    tree.pointer({PointerEvent::Kind::up, {48, option}, PointerEvent::Button::left});
    tree.pointer_leave();
    picker->close();
    picker->set_selected(0);
    require(picker->open(), "Dropdown did not open");
    const auto b = picker->popup().viewport_bounds();
    require(b.width == 198 && b.y == field.height + 1 && b.height == 120 && picker->focused(),
            "Hosted dropdown geometry");
    require(pixel(app, tree, 0, b.y + 20) == colors.borderSubtle &&
            pixel(app, tree, 100, b.y + b.height) == colors.borderSubtle, "Hosted popup lost its frame");
    require(pixel(app, tree, 116, b.y + 20) == colors.layerSelected, "The selected row is missing");
    tree.key({VK_DOWN, true});
    require(checked(0) && !checked(1), "Moving the preview changed the check mark");
    picker->set_selected(2);
    require(!checked(0) && checked(2), "A programmatic selection left the old check mark");
    picker->set_selected(0);
    tree.key({VK_ESCAPE, true});
    require(!picker->expanded() && picker->selected() == 0, "Escape committed the preview");
    picker->open();
    tree.key({VK_DOWN, true});
    tree.key({VK_RETURN, true});
    require(picker->selected() == 1, "Enter did not accept the selection");
    auto redirect = picker->on_selection([&](auto value) {
        if (value == 0) { picker->set_selected(2); }
    });
    theme.apply(*picker);
    picker->set_selected(0);
    require(picker->open() && picker->selected() == 2 && checked(2) && !checked(0),
            "An earlier handler redirected the selection but the menu kept the original check mark");
    picker->close();
    Theme{Appearance{.dark = true}}.apply(*picker);
    require(picker->open(), "Open for animated preview");
    const auto preview = [&] { return pixel(app, tree, 116, b.y + 60); };
    require(preview() == colors.layer, "Unexpected preview highlight");
    tree.key({VK_UP, true});
    expect_transition(tree, preview, colors.layer, colors.layerHover);
    tree.key({VK_ESCAPE, true});
    require(picker->open() && preview() == colors.layer, "Popup replayed the cancelled highlight");
    picker->close();
    Theme{Appearance{.textScale = 1.5f}}.apply(*picker);
    tree.update_layout();
    require(picker->desired_size().width >= 168, "Dropdown width did not scale");
    theme.apply(*picker);
    auto trigger = std::make_shared<ui::Menu>(L"Additional commands", ui::Items::strings({L"Copy"}));
    theme.apply(*trigger);
    ElementTree button(trigger);
    button.set_viewport({250, 40});
    button.update_layout();
    require(trigger->desired_size().width > 100, "Menu trigger lost its label width");
    auto commands = std::make_shared<ui::Menu>(L"Edit",
        ui::Items::strings({L"Cut", L"Copy", L"Paste", L"Select all", L"Find"}));
    theme.apply(*commands);
    auto group = std::make_shared<Element>(ElementLayout{ElementLayout::Kind::stack});
    group->add(commands);
    ElementTree host(std::make_shared<ui::PopupHost>(group));
    host.set_viewport({240, 300});
    host.update_layout();
    require(commands->open(), "The command menu did not open");
    const auto list = commands->popup().viewport_bounds();
    const auto frame = commands->popup().parent()->viewport_bounds();
    require(commands->popup().scroll_limit() == 0 && list.height == 160 &&
            list.y == frame.y + 4 && frame.height == list.height + 8, "Menu row height or vertical padding");
    commands->close();
    ui::ContextMenu menu(L"Edit", ui::Items::strings({L"Copy"}));
    theme.apply(menu);
    auto editor = std::make_shared<TextBox>(TextBox::Options{.name = L"Filter"});
    ElementWindow window(app, L"Search", 200, 120, editor);
    ui::AutoSuggest suggestions(window, editor, [](std::wstring, ui::AutoSuggest::Reply send) { send({L"London"}); });
    theme.apply(suggestions);
    require(picker->popup().tokens().background == colors.layer &&
            suggestions.popup().tokens().background == colors.layer &&
            suggestions.popup().tokens().foreground == colors.foreground, "Popup surface role");
}

void window_theme(Application& app) {
    auto panel = std::make_shared<Element>(ElementLayout{ElementLayout::Kind::stack});
    auto title = std::make_shared<Text>(L"Carbon", Text::Style{.wrap = true});
    auto button = std::make_shared<ui::Button>(L"Apply", [] {});
    panel->add(title);
    panel->add(button);
    ElementWindow window(app, L"Theme", 260, 140, panel);
    Theme theme{Appearance{.dark = true, .textScale = 1.25f}};
    theme.apply(window);
    require(button->tokens() == theme.tokens() && title->style().fontSize == 17.5f, "Tree styling");
    auto child = std::make_shared<ui::Button>(L"Save", [] {});
    ElementWindow pane(app, L"Pane", 120, 48, child, window.hwnd());
    theme.apply(pane);
    require(child->tokens() == theme.tokens(), "The pane's controls did not inherit the window theme");
    theme.apply(*title, carbon::TextStyle::headline);
    require(title->style().fontSize == 40 && title->style().wrap &&
            title->style().foreground == theme.colors().foreground, "Headline or application wrapping");
    Theme{Appearance{.highContrast = true, .colors = {.windowText = 0x258799}}}.apply(window);
    require(title->style().foreground == 0x258799, "High contrast text");
}

template<class Menu = ui::ContextMenu>
void menu_size([[maybe_unused]] Application& app) {
    if constexpr (requires(Menu& menu) { menu.set_measure({}); }) {
        ElementWindow owner(app, L"Menu size", 240, 160, std::make_shared<Element>());
        owner.show(SW_SHOWNORMAL);
        UpdateWindow(owner.hwnd());
        auto items = ui::Items::strings({L"Print", L"", L"Settings"});
        items.separator = [](std::size_t i) { return i == 1; };
        items.label = [label = items.label](std::size_t i) {
            require(i != 1, "Menu measured a separator label");
            return label(i);
        };
        Menu menu(L"Commands", items);
        const auto size = [&] {
            require(menu.show(owner, {10, 10}), "Context menu did not open");
            const auto row = menu.list().row_bounds(0);
            if (!items.height) {
                require(menu.list().row_bounds(1).height == ui::List::separatorHeight, "Menu resized a separator");
            }
            menu.close();
            return row;
        };
        Theme{Appearance{}}.apply(menu);
        const auto normal = size();
        const Theme large{Appearance{.textScale = 2.25f}};
        large.apply(menu);
        const auto scaled = size();
        require(scaled.height > normal.height, "Menu rows did not grow with the text");
        items.accelerator = [](std::size_t) { return std::wstring{L"Ctrl+F12"}; };
        menu.set_items(items);
        const auto shortcut = size();
        require(shortcut.width > scaled.width, "Menu did not reserve shortcut space");
        items.checked = [](std::size_t) { return true; };
        menu.set_items(items);
        const auto checked = size();
        require(checked.width > shortcut.width, "Menu did not reserve the check column");
        items.level = [](std::size_t) { return std::size_t{1}; };
        menu.set_items(items);
        require(size().width > checked.width, "Menu did not reserve tree indentation");
        items.height = [](std::size_t) { return 28.f; };
        menu.set_items(items);
        require(size().height == 28, "The theme replaced an explicit row height");
    }
}

void desktop(Application& app) {
    const Theme theme{Appearance{}};
    auto panel = std::make_shared<Element>(ElementLayout{ElementLayout::Kind::canvas});
    auto field = std::make_shared<ui::Dropdown>(L"Theme", ui::Items::strings({L"Light", L"Dark", L"System"}));
    field->set_preferred_size({160, 64});
    field->set_offset({20, 32});
    field->set_selected(1);
    panel->add(field);
    ElementWindow window(app, L"Select menus", 260, 300, panel);
    theme.apply(window);
    window.show(SW_SHOWNORMAL);
    UpdateWindow(window.hwnd());
    for (bool enabled : {true, false}) {
        Theme{Appearance{.animations = enabled}}.apply(*field);
        require(window.focus_element(*field), "The field did not take focus");
        auto& tree = window.elements();
        if (!enabled) {
            tree.pointer({PointerEvent::Kind::move, {68, 64}});
            require(pixel(app, tree, 122, 64) == theme.colors().layerHover, "Closed dropdown lost its hover fill");
        }
        require(field->open(), "Opening a detached popup");
        if (!enabled) {
            require(field->hovered() && pixel(app, tree, 122, 64) == theme.colors().field,
                    "Open dropdown retained its hover fill");
        }
        auto* popup = field->popup_window();
        require(popup && popup->is_open() && field->focused(), "Popup lost keyboard ownership");
        const auto list = field->popup().viewport_bounds();
        require(std::abs(list.width - 160) <= 1 && std::abs(list.height - 120) <= 1 &&
                std::abs(popup->client_bounds().width - 162) <= 1, "Detached list geometry");
        SendMessageW(window.hwnd(), WM_KEYDOWN, VK_DOWN, 0);
        SendMessageW(window.hwnd(), WM_KEYDOWN, VK_ESCAPE, 0);
        require(!field->expanded() && field->selected() == 1, "Escape accepted an uncommitted selection");
    }
    ui::ContextMenu menu(L"Commands", ui::Items::strings({L"Copy", L"Paste"}), 48);
    theme.apply(menu);
    require(menu.show(window, {20, 80}) && menu.list().tokens().background == theme.colors().layer,
            "Menu did not inherit the popup surface");
    const auto bounds = menu.list().viewport_bounds();
    require(bounds.y == 4 && std::abs(menu.popup_window()->client_bounds().height - bounds.height - 8) <= 1,
            "The context menu crowded the first or last row");
    menu.close();
}
}

int main(int argc, char** argv) try {
    const std::string_view mode = argc > 1 ? argv[1] : "";
    Application app{mode == "--warp" || mode == "--desktop-warp"};
    if (mode.starts_with("--desktop")) {
        menu_size(app);
        desktop(app);
        app.close();
        return 0;
    }
    motion();
    motion_lifetime();
    buttons(app);
    keyboard_focus(app);
    choices(app);
    slider_contrast(app);
    ranges(app);
    progress(app);
    switch_preview(app);
    disabled_rich_text(app);
    editing(app);
    scrollbars(app);
    dropdown_size(app);
    row_focus(app);
    rows(app);
    popups(app);
    window_theme(app);
    app.close();
    return 0;
} catch (const winrt::hresult_error& error) {
    std::wcerr << error.message().c_str() << L'\n';
    return 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
