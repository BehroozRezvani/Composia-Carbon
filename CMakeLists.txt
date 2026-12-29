cmake_minimum_required(VERSION 3.25)
project(ComposiaCarbon VERSION 0.1.3 LANGUAGES CXX)

option(COMPOSIA_CARBON_GALLERY "Build the interactive control gallery" ${PROJECT_IS_TOP_LEVEL})
option(COMPOSIA_CARBON_TESTS "Build renderer tests" ${PROJECT_IS_TOP_LEVEL})
option(COMPOSIA_CARBON_INSTALL "Install the library and CMake package" ${PROJECT_IS_TOP_LEVEL})

if(PROJECT_IS_TOP_LEVEL AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
if(NOT TARGET Composia::Controls)
    include(cmake/Composia.cmake)
endif()

include(cmake/RequireComposia.cmake)
if(_carbon_error)
    message(FATAL_ERROR "${_carbon_error}")
endif()

include(GNUInstallDirs)
add_library(ComposiaCarbon STATIC
    src/Theme.cpp
    src/Motion.cpp
    src/Drawing.cpp
    src/Button.cpp
    src/Choice.cpp
    src/Range.cpp
    src/Progress.cpp
    src/TextBox.cpp
    src/List.cpp
    src/Picker.cpp
    src/Window.cpp
)
add_library(Composia::Carbon ALIAS ComposiaCarbon)
set_target_properties(ComposiaCarbon PROPERTIES EXPORT_NAME Carbon DEBUG_POSTFIX d)
target_compile_features(ComposiaCarbon PUBLIC cxx_std_23)
target_compile_options(ComposiaCarbon PRIVATE /W4)
target_include_directories(ComposiaCarbon PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_link_libraries(ComposiaCarbon PUBLIC Composia::Controls PRIVATE dxguid dwmapi)

if(COMPOSIA_CARBON_GALLERY)
    add_executable(carbon-gallery WIN32 gallery/main.cpp ${COMPOSIA_MANIFEST})
    target_link_libraries(carbon-gallery PRIVATE Composia::Carbon)
    target_compile_options(carbon-gallery PRIVATE /W4 /utf-8)
endif()

if(COMPOSIA_CARBON_TESTS)
    enable_testing()
    add_executable(carbon-tests tests/main.cpp ${COMPOSIA_MANIFEST})
    target_link_libraries(carbon-tests PRIVATE Composia::Carbon)
    add_test(NAME carbon COMMAND carbon-tests)
    add_test(NAME carbon-warp COMMAND carbon-tests --warp)
    if(TARGET carbon-gallery)
        add_test(NAME gallery COMMAND carbon-gallery --smoke)
        add_test(NAME gallery-warp COMMAND carbon-gallery --smoke-warp)
    endif()
    option(COMPOSIA_CARBON_DESKTOP_TESTS "Run popup tests on an isolated desktop" OFF)
    if(COMPOSIA_CARBON_DESKTOP_TESTS)
        add_test(NAME carbon-popup COMMAND carbon-tests --desktop)
        add_test(NAME carbon-popup-warp COMMAND carbon-tests --desktop-warp)
        set_tests_properties(carbon-popup carbon-popup-warp PROPERTIES LABELS desktop RUN_SERIAL TRUE TIMEOUT 30)
    endif()
endif()

if(COMPOSIA_CARBON_INSTALL)
    include(CMakePackageConfigHelpers)
    include(cmake/SdkHeaders.cmake)
    _carbon_sdk_headers(_carbon_headers)
    if(NOT _carbon_headers)
        message(FATAL_ERROR "Cannot locate Composia headers for the installed package.")
    endif()
    configure_file(cmake/ComposiaCarbonConfig.cmake.in ComposiaCarbonConfig.cmake @ONLY)

    set(package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/ComposiaCarbon")
    install(TARGETS ComposiaCarbon EXPORT ComposiaCarbonTargets)
    install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/ComposiaCarbon)
    install(EXPORT ComposiaCarbonTargets NAMESPACE Composia:: DESTINATION ${package_dir})
    write_basic_package_version_file(ComposiaCarbonConfigVersion.cmake COMPATIBILITY SameMinorVersion)
    install(FILES cmake/RequireComposia.cmake cmake/SdkHeaders.cmake
        "${CMAKE_CURRENT_BINARY_DIR}/ComposiaCarbonConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/ComposiaCarbonConfigVersion.cmake" DESTINATION ${package_dir})
endif()
