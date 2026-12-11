cmake_minimum_required(VERSION 3.22)
file(STRINGS VERSION JD_VERSION LIMIT_COUNT 1)
project(JunkDrawer VERSION ${JD_VERSION})

# static MSVC runtime: no VC++ redistributable needed on fresh Windows PCs
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0 CACHE STRING "")

add_subdirectory(JUCE)

juce_add_gui_app(JunkDrawer
    PRODUCT_NAME "Junk Drawer"
    COMPANY_NAME "jeremiahmvze"
    BUNDLE_ID com.jeremiahmvze.junkdrawer
    VERSION ${JD_VERSION})

target_sources(JunkDrawer PRIVATE Source/Main.cpp Source/Core.cpp)
target_compile_definitions(JunkDrawer PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:JunkDrawer,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:JunkDrawer,JUCE_VERSION>")
target_link_libraries(JunkDrawer
    PRIVATE juce::juce_gui_basics juce::juce_cryptography
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# VST3 goes to C:\Program Files\Common Files\VST3, which needs admin
if (MSVC)
    target_link_options(JunkDrawer PRIVATE "/MANIFESTUAC:level='requireAdministrator'")
endif()
