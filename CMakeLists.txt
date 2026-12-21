cmake_minimum_required(VERSION 3.20)

project(always_on_top VERSION 1.0.1 LANGUAGES CXX)

include(CTest)
include(GNUInstallDirs)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(AOT_SOURCES
    src/main.cpp
    src/install.cpp
    src/native_messaging.cpp
    src/platform_common.cpp
    src/result.cpp
    src/kwin_script.cpp
)

if(WIN32)
    list(APPEND AOT_SOURCES src/platform_windows.cpp)
elseif(UNIX AND NOT APPLE)
    list(APPEND AOT_SOURCES src/platform_linux.cpp)

    find_package(X11 REQUIRED)
    list(APPEND AOT_SOURCES src/platform_x11.cpp)

    option(AOT_ENABLE_KWIN "Build the optional KDE Plasma Wayland backend" ON)
    if(AOT_ENABLE_KWIN)
        find_package(Qt6 COMPONENTS Core DBus QUIET)
        if(Qt6_FOUND)
            list(APPEND AOT_SOURCES
                src/platform_kwin.cpp
                include/aot/platform_kwin.hpp
            )
            set(AOT_HAVE_QT_DBUS TRUE)
        else()
            message(STATUS "Qt 6 Core/DBus not found; KDE Plasma Wayland support will be unavailable")
        endif()
    endif()
else()
    message(FATAL_ERROR "Unsupported operating system")
endif()

add_executable(always_on_top ${AOT_SOURCES})
target_include_directories(always_on_top PRIVATE include)

if(UNIX AND NOT APPLE)
    target_link_libraries(always_on_top PRIVATE X11::X11)
    if(AOT_HAVE_QT_DBUS)
        set_target_properties(always_on_top PROPERTIES AUTOMOC ON)
        target_link_libraries(always_on_top PRIVATE Qt6::Core Qt6::DBus)
        target_compile_definitions(always_on_top PRIVATE AOT_HAVE_QT_DBUS=1)
    endif()
endif()

if(WIN32)
    target_link_libraries(always_on_top PRIVATE user32 advapi32)
endif()

if(MSVC)
    target_compile_options(always_on_top PRIVATE /W4 /permissive-)
else()
    target_compile_options(always_on_top PRIVATE -Wall -Wextra -Wpedantic)
endif()

install(TARGETS always_on_top
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(BUILD_TESTING)
    add_executable(always_on_top_tests
        tests/test_main.cpp
        src/native_messaging.cpp
        src/platform_common.cpp
        src/result.cpp
        src/kwin_script.cpp
    )
    if(UNIX AND NOT APPLE)
        target_sources(always_on_top_tests PRIVATE src/install.cpp)
    endif()
    target_include_directories(always_on_top_tests PRIVATE include)
    if(MSVC)
        target_compile_options(always_on_top_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(always_on_top_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME always_on_top_tests COMMAND always_on_top_tests)
endif()
