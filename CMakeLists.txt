cmake_minimum_required(VERSION 3.21)
project(KEFF VERSION 0.5.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC OFF)
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
endif()
set(CMAKE_INCLUDE_CURRENT_DIR ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets OpenGLWidgets Concurrent)
find_package(OpenMP)
find_package(HDF5 CONFIG QUIET COMPONENTS C)
if(NOT HDF5_FOUND)
    find_package(HDF5 REQUIRED COMPONENTS C)
endif()
if(TARGET hdf5::hdf5-shared)
    set(KEFF_HDF5_TARGET hdf5::hdf5-shared)
elseif(TARGET hdf5::hdf5)
    set(KEFF_HDF5_TARGET hdf5::hdf5)
elseif(TARGET HDF5::HDF5)
    set(KEFF_HDF5_TARGET HDF5::HDF5)
endif()

file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS
    src/geometry/*.cpp src/model/*.cpp src/data/*.cpp src/transport/*.cpp)

add_library(keffcore STATIC ${CORE_SOURCES}
    resources/keff.qrc
    resources/packages/charged.qrc
    resources/packages/decay.qrc
    resources/packages/tutorials.qrc)
target_include_directories(keffcore PUBLIC src)
target_link_libraries(keffcore PUBLIC Qt6::Core Qt6::Gui)
if(KEFF_HDF5_TARGET)
    target_link_libraries(keffcore PUBLIC ${KEFF_HDF5_TARGET})
else()
    target_include_directories(keffcore PUBLIC ${HDF5_INCLUDE_DIRS})
    target_link_libraries(keffcore PUBLIC ${HDF5_LIBRARIES})
endif()
if(OpenMP_CXX_FOUND)
    target_link_libraries(keffcore PUBLIC OpenMP::OpenMP_CXX)
endif()

file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS src/app/*.cpp src/gl/*.cpp)

set(APP_ICON_RC "")
if(WIN32)
    set(APP_ICON_RC resources/keff.rc)
endif()

add_library(keffapp STATIC ${APP_SOURCES})
target_include_directories(keffapp PUBLIC src)
target_link_libraries(keffapp PUBLIC keffcore Qt6::Widgets Qt6::OpenGLWidgets Qt6::Concurrent)

add_executable(keff WIN32 src/main.cpp ${APP_ICON_RC})
target_include_directories(keff PRIVATE resources)
target_link_libraries(keff PRIVATE keffapp)
if(MSVC)
    target_compile_options(keff PRIVATE /W3 /permissive- /utf-8)
    target_compile_options(keffapp PRIVATE /W3 /permissive- /utf-8)
    target_compile_options(keffcore PRIVATE /W3 /permissive- /utf-8)
endif()

option(KEFF_BUILD_TESTS "Build the test and verification programs" ON)
if(KEFF_BUILD_TESTS)
    enable_testing()
    include(cmake/tests.cmake)
endif()
