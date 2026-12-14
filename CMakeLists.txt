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

# The look (Source/JDLook.h): every appearance's fonts, SIL OFL 1.1 (licences in Source/JDLookFonts/).
juce_add_binary_data(JDLookFonts HEADER_NAME JDLookFonts.h NAMESPACE JDLookFonts
    SOURCES Source/JDLookFonts/LilitaOne-Regular.ttf Source/JDLookFonts/Nunito-Variable.ttf
            Source/JDLookFonts/ChakraPetch-Regular.ttf Source/JDLookFonts/ChakraPetch-SemiBold.ttf
            Source/JDLookFonts/ChakraPetch-Bold.ttf Source/JDLookFonts/JetBrainsMono-SemiBold.ttf)

# License key secret, shared with tools/make-key. No secret, no build.
if(NOT JD_LICENSE_SECRET)
    set(JD_LICENSE_SECRET "$ENV{JD_LICENSE_SECRET}")
endif()
if(NOT JD_LICENSE_SECRET MATCHES "^[0-9a-fA-F]+$")
    message(FATAL_ERROR "JD_LICENSE_SECRET is missing. Configure with -DJD_LICENSE_SECRET=$(cat ~/.config/junk-drawer/key-secret) or set the JD_LICENSE_SECRET environment variable (a CI secret).")
endif()
target_compile_definitions(JunkDrawer PRIVATE JD_LICENSE_SECRET="${JD_LICENSE_SECRET}")

# Test helper for tools/test_keys.py; not shipped.
juce_add_console_app(JDKeyCheck)
target_sources(JDKeyCheck PRIVATE tools/key_check.cpp Source/Core.cpp)
target_compile_definitions(JDKeyCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JD_LICENSE_SECRET="${JD_LICENSE_SECRET}")
target_link_libraries(JDKeyCheck PRIVATE juce::juce_core juce::juce_cryptography)
target_compile_definitions(JunkDrawer PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:JunkDrawer,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:JunkDrawer,JUCE_VERSION>")
target_link_libraries(JunkDrawer
    PRIVATE juce::juce_gui_basics juce::juce_cryptography JDLookFonts
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# VST3 goes to C:\Program Files\Common Files\VST3, which needs admin
if (MSVC)
    target_link_options(JunkDrawer PRIVATE "/MANIFESTUAC:level='requireAdministrator'")
endif()
