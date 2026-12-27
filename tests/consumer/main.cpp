#include <composia/Carbon.hpp>

int main() {
    composia::controls::Button button{L"Save", [] {}};
    const composia::carbon::Theme theme{composia::Appearance{.dark = true}};
    theme.apply(button);
    return button.tokens() == theme.tokens() ? 0 : 1;
}
