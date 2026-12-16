cmake_minimum_required(VERSION 3.22)

project(appskywalker VERSION 4.51.1 LANGUAGES CXX)
set(VERSION_CODE 136)
set(APP_VERSION ${PROJECT_VERSION})

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTORCC ON)

# Work around to fix build issue in Qt6.8.2
# See https://bugreports.qt.io/browse/QTBUG-131707
set(QT_NO_GLOBAL_APK_TARGET_PART_OF_ALL OFF)

include(FetchContent)
find_package(Qt6 REQUIRED COMPONENTS Core Quick QuickControls2 Multimedia WebView)
message(STATUS "QT version: ${Qt6Core_VERSION}")

if (NOT ANDROID)
    find_package(Qt6 REQUIRED COMPONENTS WebEngineQuick)
endif()

qt_standard_project_setup()

add_compile_definitions(APP_VERSION="${APP_VERSION}")
add_compile_definitions(GIPHY_API_KEY="$ENV{GIPHY_API_KEY}")
add_compile_definitions(KLIPY_API_KEY="$ENV{KLIPY_API_KEY}")
add_compile_definitions(SONGLINK_API_KEY="$ENV{SONGLINK_API_KEY}")

if(CMAKE_BUILD_TYPE MATCHES Release)
    add_compile_definitions(QT_NO_DEBUG_OUTPUT)
endif()

set(ENABLE_ASAN ON)
set(ENABLE_TEST_COVERAGE OFF)

if(CMAKE_BUILD_TYPE MATCHES Debug)
    add_compile_definitions(DEBUG)
    add_compile_definitions(LEAK_SUPPRESSIONS=\"suppressions=${CMAKE_CURRENT_SOURCE_DIR}/leak_suppressions.txt\")
    add_compile_definitions(ASAN_SUPPRESSIONS=\"suppressions=${CMAKE_CURRENT_SOURCE_DIR}/asan_suppressions.txt\")
endif()

if (ANDROID)
    add_compile_definitions(USE_ANDROID_KEYSTORE)
endif()

add_compile_options(-Wall -Wextra -Werror)

message("BUILD TYPE: ${CMAKE_BUILD_TYPE}")

if (ANDROID)
    message("ANDROID ABI: ${ANDROID_ABI}")
endif()

if (NOT ANDROID AND NOT CMAKE_BUILD_TYPE MATCHES RelWithDebInfo AND ENABLE_ASAN)
    add_compile_options(-fsanitize=address)
    add_compile_options(-fno-omit-frame-pointer)
    add_link_options(-fsanitize=address)
endif()

add_subdirectory(atproto/lib)
add_subdirectory(sky_bsky)
add_subdirectory(sky_community)
add_subdirectory(sky_tools)
add_subdirectory(sky_web_tiles)
add_subdirectory(skywalker)

if (NOT ANDROID)
    add_subdirectory(test)
endif()

qt_add_executable(appskywalker
    main.cpp
)

qt_add_qml_module(appskywalker
    URI app
    VERSION ${PROJECT_VERSION}
    NO_RESOURCE_TARGET_PATH
    RESOURCES
        qtquickcontrols2.conf
        fonts/unicode.impact.ttf
        fonts/NotoSansMath-Regular.ttf
        fonts/NotoSansSymbols2-Regular.ttf
        fonts/NotoSansSymbols-Regular.ttf
        fonts/NotoColorEmoji.ttf
        images/skywalker.png
        images/klipy_watermark.svg
        images/pb_klipy_dark.svg
        images/pb_klipy_light.svg
        images/PB_tenor_logo_blue_horizontal.svg
        images/via_tenor_logo_blue.svg
        images/germ_dm_logo.png
        images/giphy_logo.png
        images/pb_giphy_dark.png
        images/buycoffee.png
        images/thats_all_folks.png
        images/dont_panic.png
        images/verified_check.svg
        images/verifier_check.svg
        images/verified_check_pink.svg
        images/verifier_check_pink.svg
        images/songlink-odesli-logo-light.png
        images/songlink-odesli-logo-dark.png
        images/spotify-logo.png
        images/tidal-logo.png
        images/amazonmusic-logo.png
        images/anghami-logo.png
        images/applemusic-logo.png
        images/audiomack-logo.png
        images/deezer-logo.png
        images/soundcloud-logo.png
        images/youtubemusic-logo.png
        images/boomplay-logo.png
        images/napster-logo.png
        images/bandcamp-logo.png
        images/webtiles-logo.svg
        images/play_circle_semi_transparent.svg
        sounds/camera-shutter-click.wav
        android/src/com/gmail/mfnboer/QPhotoPicker.java
        android/src/com/gmail/mfnboer/FileUtils.java
        android/src/com/gmail/mfnboer/GMSEmojiFontDownloader.java
        android/src/com/gmail/mfnboer/ShareUtils.java
        android/src/com/gmail/mfnboer/PasswordStorageHelper.java
        android/src/com/gmail/mfnboer/SkywalkerActivity.java
        RESOURCES android/src/com/gmail/mfnboer/FontUtils.java
        RESOURCES android/src/com/gmail/mfnboer/NewMessageChecker.java
        RESOURCES android/src/com/gmail/mfnboer/NewMessageNotifier.java
        RESOURCES android/src/com/gmail/mfnboer/SkywalkerApplication.java
        RESOURCES android/src/com/gmail/mfnboer/DirectMessageActivity.java
        RESOURCES android/src/com/gmail/mfnboer/VideoTranscoder.java
        RESOURCES android/src/com/gmail/mfnboer/NetworkUtils.java
        RESOURCES android/src/com/gmail/mfnboer/QVideoEncoder.java
        RESOURCES android/src/com/gmail/mfnboer/TextExtractor.java
        RESOURCES android/src/com/gmail/mfnboer/LanguageDetection.java
        RESOURCES android/src/com/gmail/mfnboer/VirtualKeyboardListener.java
        RESOURCES android/src/com/gmail/mfnboer/ScreenUtils.java
        RESOURCES android/src/com/gmail/mfnboer/KeyboardHeightProvider.java
        RESOURCES android/src/com/gmail/mfnboer/Translate.java
        RESOURCES android/src/com/gmail/mfnboer/EmojiPickerDialog.java
        RESOURCES android/src/com/gmail/mfnboer/SplashActivity.java
        RESOURCES android/src/com/gmail/mfnboer/WebUtils.java
)

if (ANDROID)
    FetchContent_Declare(
      android_openssl
      DOWNLOAD_EXTRACT_TIMESTAMP true
      URL      https://github.com/KDAB/android_openssl/archive/refs/heads/master.zip
#      URL_HASH MD5=c97d6ad774fab16be63b0ab40f78d945 #optional
    )
    FetchContent_MakeAvailable(android_openssl)
    include(${android_openssl_SOURCE_DIR}/android_openssl.cmake)
endif()

if (ANDROID)
    add_android_openssl_libraries(appskywalker)
endif()

set_target_properties(appskywalker PROPERTIES
    QT_ANDROID_PACKAGE_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/android
    QT_ANDROID_TARGET_SDK_VERSION 36
    QT_ANDROID_SDK_BUILD_TOOLS_REVISION 36.0.0
    QT_ANDROID_VERSION_NAME ${APP_VERSION}
    QT_ANDROID_VERSION_CODE ${VERSION_CODE})

# Qt for iOS sets MACOSX_BUNDLE_GUI_IDENTIFIER automatically since Qt 6.1.
# If you are developing for iOS or macOS you should consider setting an
# explicit, fixed bundle identifier manually though.
set_target_properties(appskywalker PROPERTIES
#    MACOSX_BUNDLE_GUI_IDENTIFIER com.example.appskywalker
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

if (CMAKE_BUILD_TYPE MATCHES Release)
    set_target_properties(appskywalker PROPERTIES
        QT_ANDROID_ABIS "arm64-v8a;armeabi-v7a"
    )
elseif(ANDROID_ABI MATCHES "x86_64")
    set_target_properties(appskywalker PROPERTIES
        QT_ANDROID_ABIS "x86_64"
    )
else()
    set_target_properties(appskywalker PROPERTIES
        QT_ANDROID_ABIS "arm64-v8a"
    )
endif()

message("QT ANDROID ABIS: ${QT_ANDROID_ABIS}")

target_link_libraries(appskywalker
    PRIVATE libatproto
    PRIVATE libskybsky
    PRIVATE libskycommunity
    PRIVATE libskytools
    PRIVATE libskywebtiles
    PRIVATE libskywalker
    PRIVATE Qt6::Core
    PRIVATE Qt6::Quick
    PRIVATE Qt6::QuickControls2
    PRIVATE Qt6::Multimedia
    PRIVATE Qt6::WebView
)

if (NOT ANDROID)
    target_link_libraries(appskywalker
        PRIVATE Qt6::WebEngineQuick
    )
endif()

include(GNUInstallDirs)
install(TARGETS appskywalker
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
