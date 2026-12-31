cmake_minimum_required(VERSION 3.20)
project(AetheriumHub VERSION 3.4.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Self-contained static MSVC runtime so Skyrim SE never hits VCRUNTIME mismatch issues.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_compile_definitions(
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
    add_compile_options(/W4 /utf-8 /EHsc /permissive-)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}/build/Release")
add_library(HubCore OBJECT
    src/AutoConfigurator.cpp
    src/AutoConfigurator.h
    src/Localization.cpp
    src/Localization.h
    src/Palette.cpp
    src/TimeMachine.cpp
    src/AtomicWrite.cpp
    src/ConfigScanner.cpp
    src/ModCategorizer.cpp
    src/AfterglowTheme.cpp
    src/RaceMenuStudio.cpp
    src/RaceMenuStudio.h
    src/RaceMenuHook.cpp
    src/RaceMenuHook.h
    src/ErrorReporter.cpp
    src/ErrorReporter.h
)
target_include_directories(HubCore PUBLIC src third_party)

add_library(AetheriumHub SHARED
    src/main.cpp
    src/VectorIcons.cpp
    src/UnifiedUI.cpp
)

target_include_directories(AetheriumHub PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)

set_target_properties(AetheriumHub PROPERTIES
    OUTPUT_NAME "AetheriumHub"
    PREFIX ""
    SUFFIX ".dll"
)

add_executable(AetheriumHub_Tests
    tests/host.cpp
    tests/test_autoconfig.cpp
    tests/test_scanner.cpp
    tests/storage.cpp
    tests/theme.cpp
    tests/domain.cpp
    tests/catalog.cpp
    tests/test_racemenu.cpp
)

target_include_directories(AetheriumHub_Tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)

target_link_libraries(AetheriumHub PRIVATE HubCore)
target_link_libraries(AetheriumHub_Tests PRIVATE HubCore)
add_dependencies(AetheriumHub_Tests AetheriumHub)

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS release/translations/en.json release/translations/de.json)
foreach(lang en de)
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/release/translations/${lang}.json" dictionary)
    string(JSON kind TYPE "${dictionary}")
    if(NOT kind STREQUAL "OBJECT")
        message(FATAL_ERROR "Invalid translation dictionary")
    endif()
endforeach()
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/release/translations/en.json" HUB_EN)
configure_file(src/English.h.in English.h @ONLY)
target_include_directories(HubCore PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
