cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${CMAKE_PROJECT_NAME} MODULE)

find_package(libobs REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)

if(ENABLE_FRONTEND_API)
  find_package(obs-frontend-api REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)
endif()

if(ENABLE_QT)
  find_package(Qt6 REQUIRED COMPONENTS Widgets Core)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core Qt6::Widgets)
  target_compile_options(
    ${CMAKE_PROJECT_NAME}
    PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
  )
  set_target_properties(
    ${CMAKE_PROJECT_NAME}
    PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON
  )
  if(OS_MACOS)
    # Xcode 26 exports several *_DEPLOYMENT_TARGET variables to build scripts, which makes
    # the compiler call AUTOMOC uses to read predefined macros fail ("conflicting deployment
    # targets"). The plugin doesn't rely on those predefines, so skip that step on macOS.
    set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES AUTOMOC_COMPILER_PREDEFINES OFF)
  endif()
endif()

target_sources(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    src/plugin-main.cpp
    src/layout-tabs.cpp
    src/layout-tabs.hpp
    src/main-canvas.cpp
    src/main-canvas.hpp
    src/source-docks.cpp
    src/source-docks.hpp
    src/connect-docks.cpp
    src/connect-docks.hpp
    src/utils/browser-panel.hpp
    src/docks/properties-dock.cpp
    src/docks/properties-dock.hpp
    src/docks/filters-dock.cpp
    src/docks/filters-dock.hpp
    src/docks/live-scenes-dock.cpp
    src/docks/live-scenes-dock.hpp
    src/docks/transform-dock.cpp
    src/docks/transform-dock.hpp
    src/dialogs/name-dialog.cpp
    src/dialogs/name-dialog.hpp
    src/utils/color.cpp
    src/utils/color.hpp
    src/utils/icon.cpp
    src/utils/icon.hpp
    src/utils/widgets/accessible-alignment-cell.cpp
    src/utils/widgets/accessible-alignment-cell.hpp
    src/utils/widgets/accessible-alignment-selector.cpp
    src/utils/widgets/accessible-alignment-selector.hpp
    src/utils/widgets/alignment-selector.cpp
    src/utils/widgets/alignment-selector.hpp
    src/utils/widgets/double-slider.cpp
    src/utils/widgets/double-slider.hpp
    src/utils/widgets/focus-scroll-spinbox.cpp
    src/utils/widgets/focus-scroll-spinbox.hpp
    src/utils/widgets/locked-checkbox.cpp
    src/utils/widgets/locked-checkbox.hpp
    src/utils/widgets/slider-ignore-scroll.cpp
    src/utils/widgets/slider-ignore-scroll.hpp
    src/utils/widgets/visibility-checkbox.cpp
    src/utils/widgets/visibility-checkbox.hpp
    src/utils/widgets/visibility-item-widget.cpp
    src/utils/widgets/visibility-item-widget.hpp
)

# Where the Chat, Activity and Stream Info docks load OBS Connect from. Users can
# change it from a dock's right-click menu ("Set Server URL..."); for a different
# default, configure with -DCONNECT_DEFAULT_URL=https://...
if(NOT DEFINED CONNECT_DEFAULT_URL)
  set(CONNECT_DEFAULT_URL "https://obs-connect.micheal-jones89.workers.dev")
endif()
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE CONNECT_DEFAULT_URL="${CONNECT_DEFAULT_URL}")

# The ported docks include their helpers as <src/...>
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})

# OBS 33's plugin manager reads the version and display name from data/manifest.json
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/buildspec.json" _manifest_buildspec)
string(JSON _displayName GET ${_manifest_buildspec} displayName)
if(OS_WINDOWS)
  set(_os_arch "windows-x64")
elseif(OS_MACOS)
  set(_os_arch "macos-universal")
else()
  set(_os_arch "linux-${CMAKE_SYSTEM_PROCESSOR}")
endif()
configure_file(cmake/manifest.json.in "${CMAKE_CURRENT_BINARY_DIR}/manifest.json" @ONLY)
# Puts manifest.json in the plugin's data folder on every platform
target_add_resource(${CMAKE_PROJECT_NAME} "${CMAKE_CURRENT_BINARY_DIR}/manifest.json")
