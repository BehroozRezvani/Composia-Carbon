#include <composia/Carbon.hpp>
#include <composia/Application.hpp>
#include <composia/Controls.hpp>
#include <composia/ElementWindow.hpp>
#include <composia/Panel.hpp>
#include <composia/ScopedSurfaceDraw.hpp>
#include <composia/Text.hpp>
#include <algorithm>
#include <cmath>

using namespace composia;
namespace ui = composia::controls;

namespace {
using Kind = ElementLayout::Kind;
using Axis = layout::Axis;
using Align = layout::Align;

auto row(float gap) {
    return std::make_shared<Element>(ElementLayout{.kind = Kind::flex, .axis = Axis::horizontal,
        .gap = gap, .crossAlign = Align::center});
}

auto stack(float gap) {
    return std::make_shared<Element>(ElementLayout{.kind = Kind::stack, .gap = gap});
}

using carbon::ButtonStyle;
using carbon::ColorScheme;
using carbon::TextStyle;

class Columns final : public Element {
public:
    Columns() : Element({.kind = Kind::grid, .gap = 32, .columns = 2}) { observe_layout(); }
    void set_scale(float scale) { minimum_ = 352 * scale; update(); }
private:
    void on_layout_updated() override { update(); }
    void update() {
        const std::size_t count = bounds().width < 2 * minimum_ + 32 ? 1 : 2;
        set_layout({.kind = Kind::grid, .gap = 32, .columns = count});
    }
    float minimum_{352};
};

struct Pool {
    std::wstring name;
    std::size_t location{}, profile{};
    int processors{4};
    bool scale{true}, backups{};
};

// The list owns a snapshot. Edits to the draft never change a realized row.
ui::Items rows(const std::vector<Pool>& pools) {
    std::vector<std::wstring> names, counts;
    for (auto& pool : pools) {
        names.push_back(pool.name);
        counts.push_back(std::to_wstring(pool.processors) + L" vCPU");
    }
    auto items = ui::Items::strings(std::move(names));
    items.accelerator = [counts = std::move(counts)](std::size_t i) { return counts.at(i); };
    return items;
}

int gallery(Application& app, int show, bool smoke) {
    auto page = stack(0);
    auto scroll = std::make_shared<ui::ScrollView>(L"Compute pools");
    scroll->set_content(page);
    auto shell = std::make_shared<Panel>(Panel::Painter{}, ElementLayout{.kind = Kind::flex,
        .axis = Axis::horizontal, .gap = 12, .padding = {16, 4, 16, 4}, .crossAlign = Align::center});
    auto mark = std::make_shared<Panel>(Panel::Painter{});
    mark->set_preferred_size({24, 24});
    mark->set_flex_shrink(false);
    auto brand = std::make_shared<Text>(L"Composia  /  Carbon");
    brand->set_flex_grow(1);
    auto mode = std::make_shared<ui::Dropdown>(L"Theme",
        ui::Items::strings({L"System", L"White", L"Gray 10", L"Gray 90", L"Gray 100"}));
    mode->set_selected(0);
    shell->add(mark);
    shell->add(brand);
    shell->add(mode);
    page->add(shell);

    auto content = std::make_shared<Element>(ElementLayout{.kind = Kind::stack, .gap = 32,
        .padding = layout::Insets::all(32)});
    page->add(content);
    std::vector<std::pair<std::shared_ptr<Text>, TextStyle>> labels;
    auto text = [&](std::wstring value, TextStyle role) {
        auto label = std::make_shared<Text>(std::move(value), Text::Style{.wrap = true});
        labels.emplace_back(label, role);
        return label;
    };
    auto top = row(12);
    auto heading = text(L"Compute pools", TextStyle::headline);
    heading->set_flex_grow(1);
    top->add(heading);
    content->add(top);
    auto columns = std::make_shared<Columns>();
    content->add(columns);
    auto overview = stack(24);
    auto form = stack(16);
    columns->add(overview);
    columns->add(form);

    auto capacity = std::make_shared<Panel>(Panel::Painter{}, ElementLayout{.kind = Kind::stack,
        .gap = 16, .padding = layout::Insets::all(16)});
    auto summary = row(12);
    auto info = stack(4);
    info->set_flex_grow(1);
    info->add(text(L"Allocated capacity", TextStyle::label));
    auto total = text(L"", TextStyle::headline);
    info->add(total);
    auto ring = std::make_shared<ui::Progress>(L"Capacity used", 0, 64);
    ring->set_preferred_size({48, 48});
    summary->add(info);
    summary->add(ring);
    auto blocks = std::make_shared<Panel>(Panel::Painter{});
    blocks->set_preferred_size({64, 72});
    auto free = text(L"", TextStyle::muted);
    capacity->add(summary);
    capacity->add(blocks);
    capacity->add(free);
    overview->add(capacity);

    std::vector<Pool> pools{{L"api-gateway", 0, 0, 8, true, true}, {L"data-pipeline", 1, 2, 6},
                            {L"event-stream", 0, 1, 4}, {L"image-worker", 2, 1, 8}, {L"staging", 1, 0, 2, false}};
    auto list = std::make_shared<ui::List>(L"Resource pools", rows(pools), 40, 200);
    list->select(0);
    auto poolTable = stack(12);
    poolTable->add(text(L"Resource pools", TextStyle::title));
    auto table = std::make_shared<Panel>(Panel::Painter{});
    table->add(list);
    poolTable->add(table);
    overview->add(poolTable);

    form->add(text(L"Configuration", TextStyle::title));
    auto name = std::make_shared<TextBox>(TextBox::Options{.name = L"Pool name", .maxLength = 48,
        .placeholder = L"Enter a pool name"});
    auto region = std::make_shared<ui::Dropdown>(L"Location",
        ui::Items::strings({L"London (eu-gb)", L"Dallas (us-south)", L"Tokyo (jp-tok)"}));
    auto profile = std::make_shared<ui::RadioGroup>(L"Profile",
        std::vector<std::wstring>{L"Balanced", L"Compute", L"Memory"}, 0, Axis::horizontal);
    for (const auto& choice : profile->children()) { choice->set_flex_grow(1); }
    auto property = [&](const wchar_t* title, const std::shared_ptr<Element>& child) {
        auto field = stack(8);
        field->add(text(title, TextStyle::label));
        field->add(child);
        form->add(field);
    };
    property(L"Pool name", name);
    property(L"Location", region);
    property(L"Profile", profile);
    auto processors = std::make_shared<ui::Slider>(L"Processors", 1, 8, 4, 1, 2);
    processors->set_flex_grow(1);
    auto cpu = text(L"", TextStyle::body);
    auto range = row(16);
    range->add(processors);
    range->add(cpu);
    property(L"Processors", range);
    auto backups = std::make_shared<ui::Toggle>(L"Enable daily backups");
    auto scale = std::make_shared<ui::Toggle>(L"Automatic scaling");
    form->add(backups);
    form->add(scale);
    auto status = text(L"", TextStyle::muted);

    int used{};
    std::shared_ptr<ui::Button> create, remove;
    auto refresh = [&](std::size_t index) {
        used = 0;
        for (auto& pool : pools) { used += pool.processors; }
        total->set_text(std::to_wstring(used) + L" / 64 vCPU");
        free->set_text(std::to_wstring(64 - used) + L" vCPU available");
        ring->set_value(used);
        blocks->invalidate();
        list->replace_items(rows(pools), index);
        list->reveal(index);
        create->set_enabled(pools.size() < 8);
        remove->set_enabled(pools.size() > 1);
    };
    auto load = [&] {
        const auto& p = pools.at(list->selected().value_or(0));
        name->set_text(p.name);
        region->set_selected(p.location);
        profile->select(p.profile);
        processors->set_value(p.processors);
        cpu->set_text(std::to_wstring(p.processors) + L" vCPU");
        scale->set_checked(p.scale);
        backups->set_checked(p.backups);
        status->set_text(L"");
    };
    auto selection = list->on_selection([&](auto i) { if (i) { load(); } });
    auto clear = [&](auto...) { status->set_text(L""); };
    auto edited = name->on_text_changed([&] {
        if (auto i = list->selected(); i && name->text() != pools[*i].name) { clear(); }
    });
    auto located = region->on_selection(clear);
    auto profiled = profile->on_selection(clear);
    auto scaled = scale->on_change(clear);
    auto checked = backups->on_change(clear);
    auto tracked = processors->on_change([&](double value) {
        const auto whole = std::lround(value);
        if (value != whole) { processors->set_value(whole); return; }
        clear();
        cpu->set_text(std::to_wstring(whole) + L" vCPU");
    });
    int serial{};
    create = std::make_shared<ui::Button>(L"New pool", [&] {
        pools.push_back({L"pool-" + std::to_wstring(++serial)});
        refresh(pools.size() - 1);
        load();
        name->request_focus();
        name->select(0, -1);
    });
    top->add(create);
    remove = std::make_shared<ui::Button>(L"Delete", [&] {
        const auto i = list->selected().value_or(0);
        pools.erase(pools.begin() + i);
        refresh(std::min(i, pools.size() - 1));
        load();
        list->request_focus();
    });
    auto reset = std::make_shared<ui::Button>(L"Revert", load);
    auto save = std::make_shared<ui::Button>(L"Save changes", [&] {
        if (name->text().find_first_not_of(L" \t") == std::wstring::npos) {
            status->set_text(L"Enter a pool name.");
            name->request_focus();
            return;
        }
        const auto i = list->selected().value_or(0);
        pools[i] = Pool{name->text(), region->selected().value_or(0), profile->selected(),
                        static_cast<int>(std::lround(processors->value())), scale->checked(), backups->checked()};
        refresh(i);
        status->set_text(L"Saved " + pools[i].name + L".");
    });
    auto actions = row(0);
    actions->add(save);
    actions->add(reset);
    actions->add(remove);
    form->add(actions);
    form->add(status);
    refresh(0);
    load();

    ElementWindow window(app, L"Composia · Carbon", 960, 720, std::make_shared<ui::PopupHost>(scroll));
    auto restyle = [&] {
        auto appearance = app.appearance();
        const auto palette = mode->selected().value_or(0);
        if (palette) { appearance.dark = palette >= 3; }
        auto colors = palette == 2 ? ColorScheme::gray10() : palette == 3 ? ColorScheme::gray90() :
                      appearance.dark ? ColorScheme::gray100() : ColorScheme::white();
        const carbon::Theme theme{appearance, colors};
        colors = theme.colors();
        theme.apply(window);
        for (const auto& [label, role] : labels) { theme.apply(*label, role); }
        theme.apply(*ring, carbon::ProgressStyle::ring);
        theme.apply(*scale, carbon::ToggleStyle::toggleSwitch);
        theme.apply(*create, ButtonStyle::tertiary);
        theme.apply(*reset, ButtonStyle::secondary);
        theme.apply(*remove, ButtonStyle::dangerGhost);
        columns->set_scale(appearance.textScale);
        const auto tile = [colors](ScopedSurfaceDraw& draw, layout::Size size) {
            draw.context()->FillRectangle({0, 0, size.width, size.height}, draw.solid_brush(colors.layer));
        };
        capacity->set_painter(tile);
        table->set_painter(tile);
        blocks->set_painter([colors, &used, contrast = appearance.highContrast](ScopedSurfaceDraw& draw, layout::Size s) {
            const float step = (s.width + 3) / 16;
            if (step <= 3) { return; }
            auto on = draw.solid_brush(contrast ? colors.foreground : colors.interactive);
            auto off = draw.solid_brush(colors.borderSubtle);
            for (int i = 0; i < 64; ++i) {
                const float x = (i % 16) * step, y = (i / 16) * 19.f;
                const D2D1_RECT_F cell{x, y, x + step - 3, y + 15};
                if (contrast && i >= used) { draw.context()->DrawRectangle(cell, on); }
                else { draw.context()->FillRectangle(cell, i < used ? on : off); }
            }
        });

        appearance.dark = true;
        const carbon::Theme inverse{appearance, ColorScheme::gray100()};
        inverse.apply(*brand);
        inverse.apply(*mode);
        mode->set_preferred_size({144 * appearance.textScale, 40 * appearance.textScale});
        auto style = brand->style();
        style.weight = DWRITE_FONT_WEIGHT_SEMI_BOLD;
        brand->set_style(style);
        shell->set_painter([ink = inverse.colors()](ScopedSurfaceDraw& draw, layout::Size size) {
            draw.context()->FillRectangle({0, 0, size.width, size.height}, draw.solid_brush(ink.background));
            draw.context()->FillRectangle({0, size.height - 1, size.width, size.height}, draw.solid_brush(ink.borderSubtle));
        });
        mark->set_painter([ink = inverse.colors()](ScopedSurfaceDraw& draw, layout::Size) {
            auto line = draw.solid_brush(ink.foreground);
            auto* dc = draw.context().get();
            for (float y : {6.f, 11.f, 16.f}) {
                dc->DrawLine({2, y}, {12, y + 5}, line, 1.5f);
                dc->DrawLine({12, y + 5}, {22, y}, line, 1.5f);
            }
            dc->DrawLine({2, 6}, {12, 1}, line, 1.5f);
            dc->DrawLine({12, 1}, {22, 6}, line, 1.5f);
        });
    };
    auto modeChanged = mode->on_selection([&](auto) { restyle(); });
    auto systemChanged = app.on_appearance_changed([&](const Appearance&) { restyle(); });
    restyle();
    if (smoke) {
        auto& tree = window.elements();
        const auto press = [&](const auto& button) {
            tree.focus(button.get());
            tree.key({VK_SPACE, true});
            tree.key({VK_SPACE, false});
        };
        tree.set_viewport({410, 680});
        tree.update_layout();
        if (form->bounds().y <= overview->bounds().y) { return 1; }
        tree.set_viewport({960, 720});
        tree.update_layout();
        if (!mode->open() || mode->popup().scroll_limit() > 0) { return 1; }
        mode->close();
        press(create);
        if (pools.size() != 6 || list->selected() != 5 || used != 32) { return 1; }
        name->set_text(L"Build farm");
        processors->set_value(6.6);
        if (processors->value() != 7 || cpu->text() != L"7 vCPU") { return 1; }
        press(save);
        if (pools.back().name != L"Build farm" || used != 35) { return 1; }
        processors->set_value(3);
        press(reset);
        if (processors->value() != 7) { return 1; }
        press(remove);
        if (pools.size() != 5 || used != 28) { return 1; }
        for (auto i : {1, 2, 3, 4}) {
            mode->set_selected(i);
            (void)window.snapshot({0, 0, 960, 720});
        }
        return 0;
    }
    window.show(show);
    return app.run();
}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int show) try {
    const std::wstring_view mode{args};
    Application app{mode == L"--smoke-warp"};
    const int result = gallery(app, show, mode == L"--smoke" || mode == L"--smoke-warp");
    app.close();
    return result;
} catch (...) {
    LOG_CAUGHT_EXCEPTION();
    return 1;
}
