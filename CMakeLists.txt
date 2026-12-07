cmake_minimum_required(VERSION 3.16)
project(QtFileManager VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(QFM_BUILD_TESTS "Build unit tests" ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Concurrent Widgets)

if(MSVC)
    add_compile_options(/W4 /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Core library: controllers, services and platform layer. No widget dependency,
# so it can be unit-tested headless.
add_library(fmcore STATIC
    src/core/navigationcontroller.h
    src/core/navigationcontroller.cpp
    src/core/bookmarkstore.h
    src/core/bookmarkstore.cpp
    src/core/preview/textpreview.h
    src/core/preview/textpreview.cpp
    src/core/platform/trash.h
    src/core/platform/trash.cpp
    src/core/services/fileoperation.h
    src/core/services/fileoperation.cpp
    src/core/services/fileopsservice.h
    src/core/services/fileopsservice.cpp
)
target_include_directories(fmcore PUBLIC src/core)
target_link_libraries(fmcore PUBLIC Qt6::Core Qt6::Concurrent)

add_executable(qfilemanager
    src/main.cpp
    src/ui/mainwindow.h
    src/ui/mainwindow.cpp
    src/ui/filepane.h
    src/ui/filepane.cpp
    src/ui/placespanel.h
    src/ui/placespanel.cpp
    src/ui/previewpane.h
    src/ui/previewpane.cpp
    src/ui/codehighlighter.h
    src/ui/codehighlighter.cpp
    src/ui/thememanager.h
    src/ui/thememanager.cpp
    src/ui/pathbar.h
    src/ui/pathbar.cpp
    src/ui/operationqueuewidget.h
    src/ui/operationqueuewidget.cpp
    src/ui/propertiesdialog.h
    src/ui/propertiesdialog.cpp
)
target_include_directories(qfilemanager PRIVATE src/ui)
target_link_libraries(qfilemanager PRIVATE fmcore Qt6::Widgets)
target_compile_definitions(qfilemanager PRIVATE PROJECT_VERSION_STRING="${PROJECT_VERSION}")
set_target_properties(qfilemanager PROPERTIES WIN32_EXECUTABLE ON MACOSX_BUNDLE ON)

if(QFM_BUILD_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    add_subdirectory(tests)
endif()
