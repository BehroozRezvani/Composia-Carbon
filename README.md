# Composia Carbon

A native [IBM Carbon](https://carbondesignsystem.com/) theme for
[Composia](https://github.com/BehroozRezvani/Composia) on Windows.
Text uses IBM Plex Sans when installed and Segoe UI otherwise.

## Installation

Place this checkout beside your app. Add these lines after `add_executable`
and replace `my_app` with your target name.

```cmake
add_subdirectory(../Composia-Carbon carbon)

target_link_libraries(my_app PRIVATE Composia::Carbon)
```

The theme requires Composia 0.4. CMake reuses your `Composia::Controls` target
or installed SDK and fetches a tested revision if neither is available.
This checkout pins [21fb0ca](https://github.com/BehroozRezvani/Composia/commit/21fb0ca939c7c0011109efbc23b76b7b7962b673).

<details>
<summary>Starting a new app</summary>

Use [Composia's Windows toolchain](https://github.com/BehroozRezvani/Composia#requirements).
Save the [usage example](#usage) as `main.cpp` and put these files beside it.

`vcpkg.json`

```json
{ "dependencies": ["wil", "cppwinrt"] }
```

`CMakeLists.txt`

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_app LANGUAGES CXX)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_subdirectory(../Composia-Carbon carbon)

add_executable(my_app WIN32 main.cpp ${COMPOSIA_MANIFEST})
target_link_libraries(my_app PRIVATE Composia::Carbon)
```

From an x64 Visual Studio developer PowerShell with `VCPKG_ROOT` set to your
vcpkg checkout, run

```powershell
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release `
  "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build build
./build/my_app.exe
```

</details>

[Install with vcpkg](ports/README.md)

## Usage

Apply the theme to the window first, then set individual control styles.
Keep the connection alive to follow Windows appearance changes.

```cpp
#include <composia/Application.hpp>
#include <composia/ElementWindow.hpp>
#include <composia/Carbon.hpp>
#include <memory>

namespace look = composia::carbon;

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int show) {
    using namespace composia;
    Application app;
    auto sync = std::make_shared<controls::Toggle>(L"Automatic sync");
    auto panel = std::make_shared<Element>(ElementLayout{
        .kind = ElementLayout::Kind::stack, .padding = layout::Insets::all(20)});
    panel->add(sync);
    ElementWindow window(app, L"Settings", 320, 160, panel);

    auto style = [&](const Appearance& appearance) {
        look::Theme theme{appearance};
        theme.apply(window);
        theme.apply(*sync, look::ToggleStyle::toggleSwitch);
    };
    style(app.appearance());
    auto follow = app.on_appearance_changed(style);
    window.show(show);
    return app.run();
}
```

Use `theme.apply_tree(*panel)` for a subtree. Style controls added later,
context menus and suggestion controllers directly with `theme.apply`.

The default palettes are White and Gray 100. To use Gray 10 or Gray 90,
pass `look::ColorScheme::gray10()` or `look::ColorScheme::gray90()` to
`Theme` as the second argument. Set `appearance.dark` to match the palette.
Windows high contrast takes priority.

Use `theme.apply(*save, look::ButtonStyle::tertiary)` for an outlined
button. The [public header](include/composia/Carbon.hpp) lists the other variants.

Carbon follows the Windows animation setting. Hovering anywhere on a
slider enlarges its thumb. Suggestion rows change immediately.

## Layout notes

- Leave the dropdown row height unset for 40 DIP rows that scale with text.
  Menus use 32 DIP rows. Increase `maxPopupHeight` for larger menu text.
- Detached dropdowns have a 4 DIP gap and a 1 DIP frame on each side.
  Popup lists use Composia’s scrollbar. Context menus and suggestions keep
  system corners and use the row height supplied by the app.
- Text fields use a uniform inset to fit a 40 DIP field.
- When a scroll view has no scrollbar, leave its edges clear so opaque
  content does not cover the keyboard focus ring.

## Gallery

Use [Composia’s Windows toolchain](https://github.com/BehroozRezvani/Composia#requirements).
From this directory in an x64 Visual Studio developer PowerShell with
`VCPKG_ROOT` set, run

```powershell
cmake -S . -B out/build -G Ninja -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release `
  "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build out/build
ctest --test-dir out/build --output-on-failure
./out/build/carbon-gallery.exe
```

The [gallery](gallery/main.cpp) edits a set of compute pools in memory.
Choose a palette in the header, change a pool's processor count and
save to update the capacity display. No cloud resources are created.

Run the optional `COMPOSIA_CARBON_DESKTOP_TESTS` on an isolated desktop.

[MIT License](LICENSE)
