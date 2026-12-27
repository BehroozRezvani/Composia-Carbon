#pragma once

#include <composia/Control.hpp>
#include <optional>

namespace composia {
class Text;
}
namespace composia::controls {
class List;
class Picker;
class ContextMenu;
class AutoSuggest;
class Progress;
}

namespace composia::carbon {

// Carbon roles in 0xRRGGBB. Layer and field refer to controls on the page background.
struct ColorScheme {
    std::uint32_t background{0xffffff}, foreground{0x161616}, textSecondary{0x525252};
    std::uint32_t textOnColor{0xffffff}, textInverse{0xffffff}, textHelper{0x6f6f6f};
    std::uint32_t layer{0xf4f4f4}, layerHover{0xe8e8e8}, layerActive{0xc6c6c6};
    std::uint32_t layerSelected{0xe0e0e0}, layerSelectedHover{0xd1d1d1};
    std::uint32_t field{0xf4f4f4}, borderSubtle{0xe0e0e0}, borderStrong{0x8d8d8d};
    std::uint32_t interactive{0x0f62fe}, focus{0x0f62fe}, success{0x24a148}, toggleOff{0x8d8d8d};
    std::uint32_t primary{0x0f62fe}, primaryHover{0x0050e6}, primaryActive{0x002d9c};
    std::uint32_t secondary{0x393939}, secondaryHover{0x474747}, secondaryActive{0x6f6f6f};
    std::uint32_t tertiary{0x0f62fe}, tertiaryHover{0x0050e6}, tertiaryActive{0x002d9c};
    std::uint32_t danger{0xda1e28}, dangerHover{0xb81921}, dangerActive{0x750e13}, dangerText{0xda1e28};
    std::uint32_t link{0x0f62fe}, linkHover{0x0043ce};
    std::uint32_t buttonDisabled{0xc6c6c6}, textOnColorDisabled{0x8d8d8d};

    [[nodiscard]] static ColorScheme white() noexcept { return {}; }
    [[nodiscard]] static ColorScheme gray10() noexcept;
    [[nodiscard]] static ColorScheme gray90() noexcept;
    [[nodiscard]] static ColorScheme gray100() noexcept;
};

enum class ButtonStyle { primary, secondary, tertiary, ghost, danger, dangerTertiary, dangerGhost };
enum class ToggleStyle { checkBox, toggleSwitch };
enum class ProgressStyle { bar, ring };
enum class TextStyle { body, muted, label, title, headline };

// A snapshot of the UI thread's appearance. Renderers retain their own values.
// Defaults to White or Gray 100. Appearance sets the title bar mode even with a
// custom scheme. System contrast colors take precedence over custom colors.
class Theme {
public:
    explicit Theme(const Appearance& = Appearance::current(), std::optional<ColorScheme> = {});
    [[nodiscard]] const ColorScheme& colors() const noexcept { return colors_; }
    [[nodiscard]] const controls::StyleTokens& tokens() const noexcept { return tokens_; }
    [[nodiscard]] bool dark() const noexcept { return dark_; }
    [[nodiscard]] bool high_contrast() const noexcept { return contrast_; }
    [[nodiscard]] bool animations() const noexcept { return animations_; }

    // Apply variants after styling the window. Style controls added later as you create them.
    void apply(ElementWindow&) const;
    void apply_tree(Element&) const;
    void apply(controls::Button&, ButtonStyle = ButtonStyle::primary) const;
    void apply(controls::Toggle&, ToggleStyle = ToggleStyle::checkBox) const;
    void apply(controls::RadioGroup&) const;
    void apply(controls::Slider&) const;
    void apply(controls::Splitter&) const;
    void apply(controls::Progress&, ProgressStyle = ProgressStyle::bar) const;
    void apply(TextBox&) const;
    void apply(controls::ScrollView&) const;
    void apply(controls::List&) const;
    void apply(controls::Picker&) const;
    void apply(controls::ContextMenu&) const;
    void apply(controls::AutoSuggest&) const;
    void apply(Text&, TextStyle = TextStyle::body) const;

private:
    ColorScheme colors_;
    controls::StyleTokens tokens_;
    bool dark_, contrast_, animations_;
};

} // namespace composia::carbon
