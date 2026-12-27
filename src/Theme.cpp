#include "Drawing.hpp"
#include <cmath>

namespace composia::carbon {

ColorScheme ColorScheme::gray10() noexcept {
    auto c = white();
    c.background = 0xf4f4f4;
    c.field = c.layer = 0xffffff;
    c.borderSubtle = 0xc6c6c6;
    return c;
}

ColorScheme ColorScheme::gray100() noexcept {
    auto c = white();
    c.background = c.textInverse = 0x161616;
    c.foreground = 0xf4f4f4;
    c.textSecondary = 0xc6c6c6;
    c.textHelper = 0xa8a8a8;
    c.layer = c.field = 0x262626;
    c.layerHover = 0x333333;
    c.layerActive = 0x525252;
    c.layerSelected = c.borderSubtle = 0x393939;
    c.layerSelectedHover = 0x474747;
    c.borderStrong = c.toggleOff = 0x6f6f6f;
    c.interactive = 0x4589ff;
    c.focus = 0xffffff;
    c.success = 0x42be65;
    c.secondary = 0x6f6f6f;
    c.secondaryHover = 0x5e5e5e;
    c.secondaryActive = 0x393939;
    c.tertiary = 0xffffff;
    c.tertiaryHover = 0xf4f4f4;
    c.tertiaryActive = 0xc6c6c6;
    c.dangerText = 0xfa4d56;
    c.link = 0x78a9ff;
    c.linkHover = 0xa6c8ff;
    c.buttonDisabled = 0x3a3a3a;
    c.textOnColorDisabled = 0x6b6b6b;
    return c;
}

ColorScheme ColorScheme::gray90() noexcept {
    auto c = gray100();
    c.background = 0x262626;
    c.layer = c.field = 0x393939;
    c.layerHover = 0x474747;
    c.layerActive = 0x6f6f6f;
    c.layerSelected = c.borderSubtle = 0x525252;
    c.layerSelectedHover = 0x636363;
    c.borderStrong = c.toggleOff = 0x8d8d8d;
    c.textHelper = 0xc6c6c6;
    c.dangerText = 0xff8389;
    c.buttonDisabled = 0x454545;
    c.textOnColorDisabled = 0x747474;
    return c;
}

std::uint32_t detail::mix(std::uint32_t a, std::uint32_t b, float amount) {
    const auto channel = [&](int shift) {
        return static_cast<unsigned>(std::lround(std::lerp(float((a >> shift) & 255), float((b >> shift) & 255), amount)));
    };
    return (channel(16) << 16) | (channel(8) << 8) | channel(0);
}

Theme::Theme(const Appearance& a, std::optional<ColorScheme> scheme)
    : colors_(scheme.value_or(a.dark ? ColorScheme::gray100() : ColorScheme::white())),
      tokens_(controls::StyleTokens::from(a)), dark_(a.dark), contrast_(a.highContrast),
      animations_(a.animations && !a.highContrast) {
    tokens_.radius = 0;
    tokens_.padding = 16;
    if (contrast_) {
        const auto& c = a.colors;
        auto& p = colors_;
        p.background = p.layer = c.window;
        p.foreground = p.textSecondary = p.textHelper = p.borderSubtle = p.focus = c.windowText;
        p.field = p.toggleOff = p.textInverse = c.buttonFace;
        p.secondary = p.tertiary = p.borderStrong = c.buttonText;
        p.textOnColor = c.highlightText;
        p.interactive = p.primary = p.success = p.danger = p.dangerText = c.highlight;
        p.primaryHover = p.primaryActive = p.secondaryHover = p.secondaryActive = c.highlight;
        p.tertiaryHover = p.tertiaryActive = p.dangerHover = p.dangerActive = c.highlight;
        p.layerHover = p.layerActive = p.layerSelected = p.layerSelectedHover = c.highlight;
        p.buttonDisabled = p.textOnColorDisabled = c.grayText;
        p.link = p.linkHover = c.hotlight;
        return;
    }
    tokens_.background = colors_.background;
    tokens_.foreground = colors_.foreground;
    tokens_.accent = colors_.interactive;
    tokens_.accentForeground = colors_.textOnColor;
    tokens_.border = colors_.borderStrong;
    tokens_.disabled = detail::mix(colors_.background, colors_.foreground, .25f);
    tokens_.focus = colors_.focus;
    tokens_.hover = colors_.layerHover;
    tokens_.pressed = colors_.layerActive;
}

} // namespace composia::carbon
