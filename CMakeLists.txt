cmake_minimum_required(VERSION 3.21)
project(omawrite-pp VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOGEN_PARALLEL 1)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Widgets and PrintSupport are for the system print dialog, which is why the
# app runs a QApplication rather than a QGuiApplication.
find_package(Qt6 REQUIRED COMPONENTS
  WebEngineQuick Core Gui Concurrent Widgets PrintSupport Qml Quick QuickControls2 DBus Test GuiPrivate)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB omawrite_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM omawrite_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
find_package(PkgConfig REQUIRED)
find_package(SQLite3 REQUIRED)
pkg_check_modules(WriterLibs REQUIRED IMPORTED_TARGET md4c>=0.6.0 tree-sitter libzip hunspell)
add_library(omawrite_core STATIC ${omawrite_sources})
target_include_directories(omawrite_core PUBLIC src)
target_link_libraries(omawrite_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Concurrent Qt6::Widgets Qt6::PrintSupport
  Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus SQLite::SQLite3 PkgConfig::WriterLibs)
target_compile_options(omawrite_core PUBLIC -Wall -Wextra)

file(GLOB_RECURSE preview_assets CONFIGURE_DEPENDS src/preview/*)
add_library(preview_assets OBJECT)
target_link_libraries(preview_assets PRIVATE Qt6::Core)
qt_add_resources(preview_assets "preview" PREFIX "/" BASE "src" FILES ${preview_assets})
add_executable(omawrite-pp src/main.cpp src/resources.qrc)
target_link_libraries(omawrite-pp PRIVATE omawrite_core preview_assets Qt6::WebEngineQuick)

include(GNUInstallDirs)
install(TARGETS omawrite-pp RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/omawrite-pp.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES pkgbuild/omawrite.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps RENAME omawrite-pp.svg)
install(FILES LICENSE fonts/OFL.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/omawrite-pp)

# The tests read the QML they drive straight from src/.
enable_testing()
add_executable(omawrite_tests tests/omawrite_tests.cpp)
target_link_libraries(omawrite_tests PRIVATE omawrite_core Qt6::Test Qt6::GuiPrivate)
add_test(NAME omawrite_tests COMMAND omawrite_tests)
# An empty platform theme keeps tests independent of the host desktop theme.
set_tests_properties(omawrite_tests PROPERTIES
  ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=")

add_executable(writing_tests tests/writing_tests.cpp src/resources.qrc)
target_link_libraries(writing_tests PRIVATE omawrite_core Qt6::Test)
add_test(NAME writing_tests COMMAND writing_tests)
set_tests_properties(writing_tests PROPERTIES
  ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=;QT_QUICK_BACKEND=software")

add_executable(editing_tests tests/editing_tests.cpp)
target_link_libraries(editing_tests PRIVATE omawrite_core Qt6::Test)
add_test(NAME editing_tests COMMAND editing_tests)
set_tests_properties(editing_tests PROPERTIES
  ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=")

add_executable(scroll_tests tests/scroll_tests.cpp)
target_link_libraries(scroll_tests PRIVATE omawrite_core Qt6::Test)
add_test(NAME scroll_tests COMMAND scroll_tests)
set_tests_properties(scroll_tests PROPERTIES
  ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=;QT_QUICK_BACKEND=software")

foreach(suite IN ITEMS content library review)
  add_executable(${suite}_tests tests/${suite}_tests.cpp)
  target_link_libraries(${suite}_tests PRIVATE omawrite_core Qt6::Test)
  add_test(NAME ${suite}_tests COMMAND ${suite}_tests)
  set_tests_properties(${suite}_tests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=;QT_QUICK_BACKEND=software")
endforeach()
install(FILES src/preview/katex/LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/omawrite-pp RENAME KaTeX-LICENSE)

add_executable(preview_tests tests/preview_tests.cpp)
target_link_libraries(preview_tests PRIVATE omawrite_core Qt6::Test preview_assets Qt6::WebEngineQuick)
add_test(NAME preview_tests COMMAND preview_tests)
set_tests_properties(preview_tests PROPERTIES
  ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=;QT_QUICK_BACKEND=software;QSG_RENDER_LOOP=basic")

# Opt-in measurements, outside the pass/fail test suite.
add_executable(writing_bench EXCLUDE_FROM_ALL tests/writing_bench.cpp src/resources.qrc)
target_link_libraries(writing_bench PRIVATE omawrite_core Qt6::Test preview_assets Qt6::WebEngineQuick)
