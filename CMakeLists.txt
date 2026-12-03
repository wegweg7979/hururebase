cmake_minimum_required(VERSION 3.21)
project(hururebase LANGUAGES CXX)

# The version lives in the spec, and the binary reads it from there: two places
# would drift, and the published 0.1.1 reported 0.1.0 because they did.
file(STRINGS "${CMAKE_SOURCE_DIR}/rpm/hururebase.spec" hururebase_spec_version REGEX "^Version:")
string(REGEX REPLACE "^Version:[ \t]+" "" HURUREBASE_VERSION "${hururebase_spec_version}")
# (applied to the executable below, where the target exists)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Test)

file(GLOB hururebase_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM hururebase_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(hururebase_core STATIC ${hururebase_sources})
target_include_directories(hururebase_core PUBLIC src)
target_link_libraries(hururebase_core PUBLIC Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2)
target_compile_options(hururebase_core PUBLIC -Wall -Wextra)

qt_add_executable(hururebase src/main.cpp)
target_link_libraries(hururebase PRIVATE hururebase_core)
target_compile_definitions(hururebase PRIVATE HURUREBASE_VERSION="${HURUREBASE_VERSION}")

set(hururebase_qml_files
  Main.qml
  VariantRow.qml
  PlanSection.qml
  ActionButton.qml)
set(hururebase_qml_sources "")
foreach(qml IN LISTS hururebase_qml_files)
  set_source_files_properties(src/${qml} PROPERTIES QT_RESOURCE_ALIAS ${qml})
  list(APPEND hururebase_qml_sources src/${qml})
endforeach()
qt_add_qml_module(hururebase
  URI hururebase
  VERSION 1.0
  RESOURCE_PREFIX /qt/qml
  OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/qml/hururebase
  QML_FILES ${hururebase_qml_sources})

enable_testing()
add_executable(hururebase_tests tests/hururebase_tests.cpp)
target_link_libraries(hururebase_tests PRIVATE hururebase_core Qt6::Test)
add_test(NAME hururebase_tests COMMAND hururebase_tests)
# Headless by property, not by whoever runs it: mock has no platform plugin, so an
# unset QT_QPA_PLATFORM aborts the test binary with no useful message. This is what
# makes %ctest in the spec a real gate.
set_tests_properties(hururebase_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
