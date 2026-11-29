cmake_minimum_required(VERSION 3.20)

project(Direnv VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_AUTOMOC ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(QtCreator REQUIRED COMPONENTS Core ProjectExplorer CMakeProjectManager)
find_package(Qt6 REQUIRED COMPONENTS Widgets)

if(IDE_VERSION VERSION_LESS 19)
  message(FATAL_ERROR "Qt Creator ${IDE_VERSION} is not supported, 19 or newer is needed.")
endif()

option(WITH_TESTS "Build the unit tests" ON)

add_qtc_plugin(Direnv
  SKIP_TRANSLATION
  PLUGIN_DEPENDS
    QtCreator::Core
    QtCreator::ProjectExplorer
    QtCreator::CMakeProjectManager
  DEPENDS
    Qt::Widgets
    QtCreator::ExtensionSystem
    QtCreator::Utils
  SOURCES
    src/cmakesupport.cpp
    src/cmakesupport.h
    src/direnvexport.cpp
    src/direnvexport.h
    src/direnvmanager.cpp
    src/direnvmanager.h
    src/direnvplugin.cpp
    src/direnvtr.h
)

# Since Qt Creator 20 a CMake project creates the kits of its presets in its
# constructor, see src/cmakesupport.cpp. Older versions create them later.
if(IDE_VERSION VERSION_GREATER_EQUAL 20)
  target_compile_definitions(Direnv PRIVATE DIRENV_PRESET_KITS_IN_CONSTRUCTOR)
endif()

if(WITH_TESTS)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  enable_testing()

  add_executable(tst_direnvexport tests/tst_direnvexport.cpp src/direnvexport.cpp)
  target_include_directories(tst_direnvexport PRIVATE src)
  target_link_libraries(tst_direnvexport PRIVATE QtCreator::Utils Qt::Test)
  add_test(NAME tst_direnvexport COMMAND tst_direnvexport)
endif()
