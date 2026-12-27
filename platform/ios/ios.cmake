#
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
#
# platform/ios/ios.cmake -- the iOS half of the `clove` target, included from
# CMakeLists.txt inside if(IOS), after add_executable(clove MACOSX_BUNDLE ...).
#
#   - names, version, bundle id         -> Info.plist (platform/ios/Info.plist.in)
#   - app icon                          -> an asset catalog generated into the
#                                          build directory, compiled by actool
#   - launch-screen colour              -> a generated LaunchScreen.storyboard
#   - privacy manifest                  -> PrivacyInfo.xcprivacy, as it is
#   - code signing                      -> off unless CLOVE_IOS_TEAM_ID is set
#   - the game                          -> copied into <App>.app/game/ after
#                                          every build (platform/ios/bundle_game.sh)
#
# The CLOVE_IOS_* cache variables are declared at the top of CMakeLists.txt.
# docs/IOS_PORT.md explains how to drive all of this (platform/ios/build_ios.sh).

set(CLOVE_IOS_DIR "${CMAKE_CURRENT_LIST_DIR}")
set(CLOVE_IOS_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/ios")
file(MAKE_DIRECTORY "${CLOVE_IOS_GEN_DIR}")

# Writes a generated file only when its content changes, so a re-configure
# does not make Xcode re-run actool for nothing.
function(clove_ios_write path content)
    if(EXISTS "${path}")
        file(READ "${path}" old)
        if(old STREQUAL content)
            return()
        endif()
    endif()
    file(WRITE "${path}" "${content}")
endfunction()

# ----------------------------------------------------------------------------
# Names. CLOVE_IOS_APP_NAME names the executable and the .app (no spaces);
# CLOVE_IOS_DISPLAY_NAME is what the home screen shows under the icon.
# ----------------------------------------------------------------------------
if(CLOVE_IOS_DISPLAY_NAME STREQUAL "")
    set(CLOVE_IOS_PLIST_DISPLAY_NAME "${CLOVE_IOS_APP_NAME}")
else()
    set(CLOVE_IOS_PLIST_DISPLAY_NAME "${CLOVE_IOS_DISPLAY_NAME}")
endif()
# The template is XML.
function(clove_ios_xml text out)
    string(REPLACE "&" "&amp;" text "${text}")
    string(REPLACE "<" "&lt;"  text "${text}")
    string(REPLACE ">" "&gt;"  text "${text}")
    set(${out} "${text}" PARENT_SCOPE)
endfunction()
clove_ios_xml("${CLOVE_IOS_PLIST_DISPLAY_NAME}" CLOVE_IOS_PLIST_DISPLAY_NAME)

# ----------------------------------------------------------------------------
# The Files app. With CLOVE_IOS_FILES the app's Documents folder
# (love.filesystem.getHomeDirectory() .. "/Documents") is "On My iPhone" ->
# the app in the Files app, so what a game writes there (a photo of the
# player's work, say) can be opened, shared or deleted. Saves belong in the
# save directory, which the Files app never shows.
# ----------------------------------------------------------------------------
set(CLOVE_IOS_PLIST_FILES "")
if(CLOVE_IOS_FILES)
    set(CLOVE_IOS_PLIST_FILES "<key>UIFileSharingEnabled</key>
	<true/>
	<key>LSSupportsOpeningDocumentsInPlace</key>
	<true/>")
endif()

# ----------------------------------------------------------------------------
# The ways the picture may stand. An iPhone has no upside-down portrait: a
# player answers a call with the phone the right way up (SDL says so too).
# ----------------------------------------------------------------------------
set(clove_landscape LandscapeLeft LandscapeRight)
if(CLOVE_IOS_ORIENTATION STREQUAL "landscape")
    set(clove_phone ${clove_landscape})
    set(clove_pad ${clove_landscape})
elseif(CLOVE_IOS_ORIENTATION STREQUAL "portrait")
    set(clove_phone Portrait)
    set(clove_pad Portrait PortraitUpsideDown)
else() # any
    set(clove_phone Portrait ${clove_landscape})
    set(clove_pad Portrait PortraitUpsideDown ${clove_landscape})
endif()
function(clove_ios_orientations out)
    set(entries "")
    foreach(name ${ARGN})
        string(APPEND entries "		<string>UIInterfaceOrientation${name}</string>\n")
    endforeach()
    set(${out} "<array>\n${entries}	</array>" PARENT_SCOPE)
endfunction()
clove_ios_orientations(CLOVE_IOS_PLIST_ORIENTATIONS_PHONE ${clove_phone})
clove_ios_orientations(CLOVE_IOS_PLIST_ORIENTATIONS_PAD ${clove_pad})

# ----------------------------------------------------------------------------
# The photo library. "Save Image" in the share sheet (love.system.share())
# asks the player once, with this text; iOS ends an app that has none, so
# without it the sheet leaves the entry out (src/platform/share_ios.m).
# ----------------------------------------------------------------------------
set(CLOVE_IOS_PLIST_PHOTOS "")
if(NOT CLOVE_IOS_PHOTOS_TEXT STREQUAL "")
    clove_ios_xml("${CLOVE_IOS_PHOTOS_TEXT}" clove_photos_text)
    set(CLOVE_IOS_PLIST_PHOTOS "<key>NSPhotoLibraryAddUsageDescription</key>
	<string>${clove_photos_text}</string>")
endif()

# ----------------------------------------------------------------------------
# Launch screen: a storyboard whose only view is CLOVE_IOS_LAUNCH_COLOR,
# compiled by ibtool in Xcode's resources phase (UILaunchStoryboardName in
# Info.plist). iOS shows it from the tap until the app draws, and SDL keeps a
# copy of it on screen until the game's first event pump, so loading the game
# shows that colour, not black or white.
# (UILaunchScreen's UIColorName, the asset-catalog way, came out black on the
# iOS 26.2 simulator with Xcode 27.3 in both light and dark mode, even though
# the colour was in Assets.car; the storyboard works everywhere.)
# ----------------------------------------------------------------------------
function(clove_ios_color_component hex out)
    math(EXPR v "0x${hex}")
    math(EXPR whole "${v} / 255")
    math(EXPR frac "(${v} % 255) * 1000000 / 255")
    string(LENGTH "${frac}" n)
    while(n LESS 6)
        set(frac "0${frac}")
        math(EXPR n "${n} + 1")
    endwhile()
    set(${out} "${whole}.${frac}" PARENT_SCOPE)
endfunction()
string(SUBSTRING "${CLOVE_IOS_LAUNCH_COLOR}" 0 2 clove_hex)
clove_ios_color_component(${clove_hex} clove_r)
string(SUBSTRING "${CLOVE_IOS_LAUNCH_COLOR}" 2 2 clove_hex)
clove_ios_color_component(${clove_hex} clove_g)
string(SUBSTRING "${CLOVE_IOS_LAUNCH_COLOR}" 4 2 clove_hex)
clove_ios_color_component(${clove_hex} clove_b)
set(CLOVE_IOS_LAUNCH_STORYBOARD "${CLOVE_IOS_GEN_DIR}/LaunchScreen.storyboard")
clove_ios_write("${CLOVE_IOS_LAUNCH_STORYBOARD}"
"<?xml version=\"1.0\" encoding=\"UTF-8\"?>
<!-- Generated by platform/ios/ios.cmake from CLOVE_IOS_LAUNCH_COLOR=${CLOVE_IOS_LAUNCH_COLOR}. -->
<document type=\"com.apple.InterfaceBuilder3.CocoaTouch.Storyboard.XIB\" version=\"3.0\" toolsVersion=\"23504\" targetRuntime=\"iOS.CocoaTouch\" propertyAccessControl=\"none\" useAutolayout=\"YES\" launchScreen=\"YES\" useTraitCollections=\"YES\" useSafeAreas=\"YES\" colorMatched=\"YES\" initialViewController=\"01J-lp-oVM\">
    <dependencies>
        <plugIn identifier=\"com.apple.InterfaceBuilder.IBCocoaTouchPlugin\" version=\"23506\"/>
        <capability name=\"Safe area layout guides\" minToolsVersion=\"9.0\"/>
        <capability name=\"documents saved in the Xcode 8 format\" minToolsVersion=\"8.0\"/>
    </dependencies>
    <scenes>
        <scene sceneID=\"EHf-IW-A2E\">
            <objects>
                <viewController id=\"01J-lp-oVM\" sceneMemberID=\"viewController\">
                    <view key=\"view\" contentMode=\"scaleToFill\" id=\"Ze5-6b-2t3\">
                        <rect key=\"frame\" x=\"0.0\" y=\"0.0\" width=\"852\" height=\"393\"/>
                        <autoresizingMask key=\"autoresizingMask\" widthSizable=\"YES\" heightSizable=\"YES\"/>
                        <viewLayoutGuide key=\"safeArea\" id=\"6Tk-OE-BBY\"/>
                        <color key=\"backgroundColor\" red=\"${clove_r}\" green=\"${clove_g}\" blue=\"${clove_b}\" alpha=\"1\" colorSpace=\"custom\" customColorSpace=\"sRGB\"/>
                    </view>
                </viewController>
                <placeholder placeholderIdentifier=\"IBFirstResponder\" id=\"iYj-Kq-Ea1\" userLabel=\"First Responder\" sceneMemberID=\"firstResponder\"/>
            </objects>
        </scene>
    </scenes>
</document>
")

# ----------------------------------------------------------------------------
# App icon: an asset catalog with one 1024 x 1024 image; actool makes every
# size the device asks for and Xcode adds CFBundleIcons to the Info.plist.
# ----------------------------------------------------------------------------
if(NOT CLOVE_IOS_ICON STREQUAL "")
    get_filename_component(CLOVE_IOS_ICON_SOURCE "${CLOVE_IOS_ICON}" ABSOLUTE)
    if(NOT EXISTS "${CLOVE_IOS_ICON_SOURCE}")
        message(FATAL_ERROR "CLOVE_IOS_ICON: no such file '${CLOVE_IOS_ICON}'")
    endif()
elseif(EXISTS "${CLOVE_IOS_GAME_DIR}/icon.png")
    set(CLOVE_IOS_ICON_SOURCE "${CLOVE_IOS_GAME_DIR}/icon.png")
else()
    set(CLOVE_IOS_ICON_SOURCE "${CLOVE_IOS_DIR}/icon.png")
endif()

set(CLOVE_IOS_ASSETS "${CLOVE_IOS_GEN_DIR}/Assets.xcassets")
set(clove_icon_png "${CLOVE_IOS_ASSETS}/AppIcon.appiconset/AppIcon-1024.png")
file(MAKE_DIRECTORY "${CLOVE_IOS_ASSETS}/AppIcon.appiconset")

clove_ios_write("${CLOVE_IOS_ASSETS}/Contents.json"
"{\n  \"info\" : { \"author\" : \"xcode\", \"version\" : 1 }\n}\n")
clove_ios_write("${CLOVE_IOS_ASSETS}/AppIcon.appiconset/Contents.json"
"{
  \"images\" : [
    { \"filename\" : \"AppIcon-1024.png\", \"idiom\" : \"universal\", \"platform\" : \"ios\", \"size\" : \"1024x1024\" }
  ],
  \"info\" : { \"author\" : \"xcode\", \"version\" : 1 }
}
")

# The 1024 x 1024 icon is made at configure time (make_icon.swift: whole-
# number nearest-neighbour scaling for pixel art, flattened onto
# CLOVE_IOS_ICON_BACKGROUND), and only again when the source, the background
# or the script change.
file(SHA256 "${CLOVE_IOS_ICON_SOURCE}" clove_icon_hash)
file(SHA256 "${CLOVE_IOS_DIR}/make_icon.swift" clove_script_hash)
set(clove_icon_stamp "${CLOVE_IOS_GEN_DIR}/AppIcon.stamp")
set(clove_icon_key "${clove_icon_hash} ${clove_script_hash} ${CLOVE_IOS_ICON_BACKGROUND}")
set(clove_icon_old "")
if(EXISTS "${clove_icon_stamp}")
    file(READ "${clove_icon_stamp}" clove_icon_old)
endif()
if(NOT EXISTS "${clove_icon_png}" OR NOT clove_icon_old STREQUAL clove_icon_key)
    # --sdk macosx: the script runs on this Mac, whatever SDKROOT says.
    execute_process(
        COMMAND xcrun --sdk macosx swift "${CLOVE_IOS_DIR}/make_icon.swift"
                "${CLOVE_IOS_ICON_SOURCE}" "${clove_icon_png}" "${CLOVE_IOS_ICON_BACKGROUND}"
        RESULT_VARIABLE clove_rc
        OUTPUT_VARIABLE clove_out
        ERROR_VARIABLE  clove_err)
    if(NOT clove_rc EQUAL 0)
        message(FATAL_ERROR "iOS app icon from ${CLOVE_IOS_ICON_SOURCE} failed:\n${clove_out}${clove_err}")
    endif()
    file(WRITE "${clove_icon_stamp}" "${clove_icon_key}")
endif()
message(STATUS "iOS app icon: ${CLOVE_IOS_ICON_SOURCE}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CLOVE_IOS_ICON_SOURCE}" "${CLOVE_IOS_DIR}/make_icon.swift")

# Listed as resources, all three land in Xcode's "Copy Bundle Resources" phase:
# actool compiles the catalog into Assets.car + the icon files (and merges
# CFBundleIcons into the Info.plist), ibtool the storyboard. The privacy
# manifest is copied as it is to the root of the app, where Apple looks for it;
# check_app.py, run by build_ios.sh, compares it with the built program.
set(CLOVE_IOS_PRIVACY "${CLOVE_IOS_DIR}/PrivacyInfo.xcprivacy")
set(CLOVE_IOS_RESOURCES
    "${CLOVE_IOS_ASSETS}" "${CLOVE_IOS_LAUNCH_STORYBOARD}" "${CLOVE_IOS_PRIVACY}")
target_sources(clove PRIVATE ${CLOVE_IOS_RESOURCES})
set_source_files_properties(${CLOVE_IOS_RESOURCES}
    PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
# The type Xcode itself gives such a file; CMake does not know the extension.
set_source_files_properties("${CLOVE_IOS_PRIVACY}"
    PROPERTIES XCODE_LAST_KNOWN_FILE_TYPE text.xml)

# The engine's Objective-C, the iOS halves of src/platform:
# - audio_session.m makes the AVAudioSession Playback and reads it back
#   (platform_audioOpened, platform.c);
# - haptics_ios.m is love.haptics;
# - motion_ios.m is the sensor of love.motion;
# - share_ios.m is love.system.share();
# - ios_window.m is SDL's view controller and the ways it may turn.
# SDL3-static links AVFoundation already; named here because CLove uses it too.
# The files written for ARC say so; audio_session.m keeps nothing.
set(CLOVE_IOS_ARC_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/haptics_ios.m"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/motion_ios.m"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/share_ios.m"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/ios_window.m")
set_source_files_properties(${CLOVE_IOS_ARC_SOURCES} PROPERTIES COMPILE_FLAGS "-fobjc-arc")
target_sources(clove PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/audio_session.m" ${CLOVE_IOS_ARC_SOURCES})
foreach(framework AVFoundation CoreHaptics CoreMotion)
    find_library(CLOVE_IOS_${framework}_LIB ${framework} REQUIRED)
    target_link_libraries(clove "${CLOVE_IOS_${framework}_LIB}")
endforeach()

# love.store: StoreKit 2 has no Objective-C, so this one file is Swift, with
# src/platform/store.h as the bridging header. The Swift runtime is part of
# iOS; nothing is added to the bundle.
set(CMAKE_Swift_LANGUAGE_VERSION 5)
enable_language(Swift)
target_sources(clove PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/store_ios.swift")
find_library(CLOVE_IOS_StoreKit_LIB StoreKit REQUIRED)
target_link_libraries(clove "${CLOVE_IOS_StoreKit_LIB}")
set_target_properties(clove PROPERTIES
    Swift_MODULE_NAME clove_app
    XCODE_ATTRIBUTE_SWIFT_OBJC_BRIDGING_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/store.h")

# tests/ios_store/run.sh only: Xcode's local store (StoreKitTest) inside the
# app. The framework belongs to Xcode, so such an app runs in the Simulator
# alone, and never goes to a player.
option(CLOVE_IOS_STORE_TEST "Build Xcode's local test store into the app (tests/ios_store)" OFF)
if(CLOVE_IOS_STORE_TEST)
    if(NOT CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator")
        message(FATAL_ERROR "CLOVE_IOS_STORE_TEST is for the Simulator only")
    endif()
    target_sources(clove PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/ios_store/session.swift"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/ios_store/session.c")
    set_target_properties(clove PROPERTIES
        XCODE_ATTRIBUTE_FRAMEWORK_SEARCH_PATHS "$(PLATFORM_DIR)/Developer/Library/Frameworks"
        XCODE_ATTRIBUTE_SWIFT_INCLUDE_PATHS "$(PLATFORM_DIR)/Developer/usr/lib"
        XCODE_ATTRIBUTE_LIBRARY_SEARCH_PATHS "$(PLATFORM_DIR)/Developer/usr/lib")
    target_link_libraries(clove "-framework StoreKitTest")
endif()

# ----------------------------------------------------------------------------
# Bundle properties
# ----------------------------------------------------------------------------
set_target_properties(clove PROPERTIES
    OUTPUT_NAME                        "${CLOVE_IOS_APP_NAME}"
    RESOURCE                           "${CLOVE_IOS_RESOURCES}"
    MACOSX_BUNDLE_INFO_PLIST           "${CLOVE_IOS_DIR}/Info.plist.in"
    MACOSX_BUNDLE_BUNDLE_NAME          "${CLOVE_IOS_APP_NAME}"
    MACOSX_BUNDLE_EXECUTABLE_NAME      "${CLOVE_IOS_APP_NAME}"
    MACOSX_BUNDLE_GUI_IDENTIFIER       "${CLOVE_IOS_BUNDLE_ID}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${CLOVE_IOS_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION       "${CLOVE_IOS_BUILD}"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER          "${CLOVE_IOS_BUNDLE_ID}"
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY             "1,2"
    XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon"
    # `xcodebuild archive` (TestFlight, App Store) only puts the app into the
    # archive's Products/Applications when the target is installed;
    # CMakeLists.txt sets SKIP_INSTALL=YES for everything else.
    XCODE_ATTRIBUTE_SKIP_INSTALL                       "NO"
    XCODE_ATTRIBUTE_INSTALL_PATH                       "$(LOCAL_APPS_DIR)")

# Signing. Without a team (the default) nothing is signed: that is all the
# simulator needs, and it is enough for a device build that only has to
# compile and link (build_ios.sh --sdk iphoneos). With CLOVE_IOS_TEAM_ID set,
# Xcode signs automatically with that team; a first device build also needs
# `-allowProvisioningUpdates` on the xcodebuild command line so Xcode may
# create the provisioning profile (see docs/IOS_PORT.md).
if(CLOVE_IOS_TEAM_ID STREQUAL "")
    set_target_properties(clove PROPERTIES
        XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO")
else()
    set_target_properties(clove PROPERTIES
        XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "YES"
        XCODE_ATTRIBUTE_CODE_SIGN_STYLE      "Automatic"
        XCODE_ATTRIBUTE_DEVELOPMENT_TEAM     "${CLOVE_IOS_TEAM_ID}"
        XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY   "${CLOVE_IOS_CODE_SIGN_IDENTITY}")
endif()

# ----------------------------------------------------------------------------
# The game goes into <App>.app/game/, which platform_init() chdir()s into at
# launch. Copied after every build so script edits always land, by a script
# that also honours the game's .cloveignore (read at build time, so editing
# it needs no re-configure). Not VERBATIM: under the Xcode generator the
# bundle path contains ${EFFECTIVE_PLATFORM_NAME}, which the build's shell
# has to expand.
# ----------------------------------------------------------------------------
add_custom_command(TARGET clove POST_BUILD
    COMMAND /bin/sh "${CLOVE_IOS_DIR}/bundle_game.sh"
            "${CLOVE_IOS_GAME_DIR}" "$<TARGET_BUNDLE_DIR:clove>/game"
    COMMENT "Bundling the game from ${CLOVE_IOS_GAME_DIR}")
