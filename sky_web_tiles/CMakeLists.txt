set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(FetchContent)
find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 Core HttpServer)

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

qt_add_qml_module(libskywebtiles
    VERSION 1.0
    URI sky_web_tiles
    IMPORT_PATH .
    SOURCES
        web_tile_list_model.h
        web_tile_list_model.cpp
        web_tile_server.h
        web_tile_server.cpp
        web_tile_utils.h
        web_tile_utils.cpp
        web_tile_view.h
        web_tile_view.cpp
        SOURCES web_tile_enums.h
        SOURCES web_tile_client.h
        SOURCES web_tile_client.cpp
        SOURCES installed_web_tile_cache.h
        SOURCES installed_web_tile_cache.cpp
)

if (NOT ANDROID)
    if (ENABLE_TEST_COVERAGE)
        set(COVERAGE_LIB -lgcov)
    endif()

    target_link_libraries(libskywebtiles
        ${COVERAGE_LIB}
    )
endif()

target_link_libraries(libskywebtiles PRIVATE
    libatproto
    libskytools
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Core
    Qt6::HttpServer
)

target_include_directories(libskywebtiles INTERFACE ${CMAKE_CURRENT_SOURCE_DIR} ..)
