set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(FetchContent)
find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 Core)

if(CMAKE_BUILD_TYPE MATCHES Release)
    add_compile_definitions(QT_NO_DEBUG_OUTPUT)
endif()

add_compile_options(-Wall -Wextra -Werror)

if (NOT ANDROID AND NOT CMAKE_BUILD_TYPE MATCHES RelWithDebInfo)
    if (ENABLE_ASAN)
        add_compile_options(-fsanitize=address)
        add_compile_options(-fno-omit-frame-pointer)
        add_link_options(-fsanitize=address)
    endif()

    if (ENABLE_TEST_COVERAGE)
        add_compile_options(-fprofile-arcs -ftest-coverage)
        add_link_options(-fprofile-arcs -ftest-coverage)
    endif()
endif()

include_directories(..)

qt_add_qml_module(libskycommunity
    VERSION 1.0
    URI sky_community
    IMPORT_PATH .
    SOURCES
        atmo_rsvp.h
        atmo_rsvp.cpp
        atmo_rsvp_cache.h
        atmo_rsvp_cache.cpp
        atmo_rsvp_client.h
        atmo_rsvp_client.cpp
        community_calendar.h
        community_calendar.cpp
        community_enums.h
        community_location.h
        community_location.cpp
)

if (NOT ANDROID)
    if (ENABLE_TEST_COVERAGE)
        set(COVERAGE_LIB -lgcov)
    endif()

    target_link_libraries(libskycommunity
        ${COVERAGE_LIB}
    )
endif()

target_link_libraries(libskycommunity PRIVATE
    libatproto
    libskybsky
    libskytools
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Core
)

target_include_directories(libskycommunity INTERFACE ${CMAKE_CURRENT_SOURCE_DIR} ..)
