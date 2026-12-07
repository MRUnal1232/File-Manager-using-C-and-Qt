cmake_minimum_required(VERSION 3.16)
project(QtFileManager VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

option(QFM_BUILD_TESTS "Build unit tests" ON)
option(QFM_BUILD_BENCHMARKS "Build the qfm_bench performance tool" ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Concurrent Sql Widgets)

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
    src/core/search/searchquery.h
    src/core/search/searchquery.cpp
    src/core/search/searchindex.h
    src/core/search/searchindex.cpp
    src/core/search/searchservice.h
    src/core/search/searchservice.cpp
    src/core/duplicates/duplicatefinder.h
    src/core/duplicates/duplicatefinder.cpp
    src/core/diskusage/diskanalyzer.h
    src/core/diskusage/diskanalyzer.cpp
    src/core/rename/batchrename.h
    src/core/rename/batchrename.cpp
    src/core/organizer/rule.h
    src/core/organizer/rule.cpp
    src/core/organizer/organizerservice.h
    src/core/organizer/organizerservice.cpp
    src/core/platform/trash.h
    src/core/platform/trash.cpp
    src/core/services/fileoperation.h
    src/core/services/fileoperation.cpp
    src/core/services/fileopsservice.h
    src/core/services/fileopsservice.cpp
)
target_include_directories(fmcore PUBLIC src/core)
target_link_libraries(fmcore PUBLIC Qt6::Core Qt6::Concurrent Qt6::Sql)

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
    src/ui/searchpanel.h
    src/ui/searchpanel.cpp
    src/ui/duplicatesdialog.h
    src/ui/duplicatesdialog.cpp
    src/ui/diskusagedialog.h
    src/ui/diskusagedialog.cpp
    src/ui/treemapwidget.h
    src/ui/treemapwidget.cpp
    src/ui/conflictprompt.h
    src/ui/conflictprompt.cpp
    src/ui/batchrenamedialog.h
    src/ui/batchrenamedialog.cpp
    src/ui/organizerdialog.h
    src/ui/organizerdialog.cpp
    src/ui/pathbar.h
    src/ui/pathbar.cpp
    src/ui/operationqueuewidget.h
    src/ui/operationqueuewidget.cpp
    src/ui/propertiesdialog.h
    src/ui/propertiesdialog.cpp
    packaging/icons/icons.qrc
)
if(WIN32)
    # Icon and version info for qfilemanager.exe
    set(QFM_ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/packaging/icons/qfilemanager.ico")
    configure_file(packaging/windows/qfilemanager.rc.in ${CMAKE_CURRENT_BINARY_DIR}/qfilemanager.rc @ONLY)
    target_sources(qfilemanager PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/qfilemanager.rc)
endif()
target_include_directories(qfilemanager PRIVATE src/ui)
target_link_libraries(qfilemanager PRIVATE fmcore Qt6::Widgets)
target_compile_definitions(qfilemanager PRIVATE PROJECT_VERSION_STRING="${PROJECT_VERSION}")
set_target_properties(qfilemanager PROPERTIES WIN32_EXECUTABLE ON MACOSX_BUNDLE ON)

# Install layout, used by the packaging scripts in packaging/
# (cmake --install build --prefix <dir>).
include(GNUInstallDirs)
install(TARGETS qfilemanager
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(UNIX AND NOT APPLE)
    install(FILES packaging/linux/qfilemanager.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES packaging/linux/qfilemanager.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
    install(FILES packaging/icons/qfilemanager.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
    install(FILES packaging/icons/qfilemanager.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps)
endif()

if(QFM_BUILD_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    add_subdirectory(tests)
endif()

if(QFM_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()
