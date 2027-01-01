cmake_minimum_required(VERSION 3.21)
project(KEFF VERSION 0.6.0 LANGUAGES CXX)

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
find_package(ZLIB REQUIRED)
find_package(OpenCASCADE CONFIG REQUIRED)
if(TARGET TKDESTEP)
    set(KEFF_OCCT_EXCHANGE TKDESTEP TKDEIGES)
else()
    set(KEFF_OCCT_EXCHANGE TKXDESTEP TKXDEIGES TKSTEP TKIGES)
endif()
set(KEFF_OCCT_TARGETS ${KEFF_OCCT_EXCHANGE} TKXCAF TKLCAF TKCDF TKMesh TKShHealing TKTopAlgo TKBRep TKGeomAlgo TKGeomBase TKG3d TKG2d TKMath TKernel)
find_package(HDF5 CONFIG QUIET COMPONENTS C)
if(NOT HDF5_FOUND)
    find_package(HDF5 REQUIRED COMPONENTS C)
endif()
if(TARGET hdf5::hdf5-shared)
    set(KEFF_HDF5_TARGET hdf5::hdf5-shared)
elseif(TARGET hdf5::hdf5-static)
    set(KEFF_HDF5_TARGET hdf5::hdf5-static)
elseif(TARGET hdf5-static)
    set(KEFF_HDF5_TARGET hdf5-static)
elseif(TARGET hdf5::hdf5)
    set(KEFF_HDF5_TARGET hdf5::hdf5)
elseif(TARGET HDF5::HDF5)
    set(KEFF_HDF5_TARGET HDF5::HDF5)
endif()

file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS
    src/geometry/*.cpp src/import/*.cpp src/model/*.cpp src/data/*.cpp src/transport/*.cpp)

add_library(keffcore STATIC ${CORE_SOURCES}
    resources/keff.qrc
    resources/packages/charged.qrc
    resources/packages/decay.qrc
    resources/packages/tutorials.qrc)
target_include_directories(keffcore PUBLIC src)
target_link_libraries(keffcore PUBLIC Qt6::Core Qt6::Gui)
target_include_directories(keffcore PRIVATE ${OpenCASCADE_INCLUDE_DIR})
target_link_libraries(keffcore PRIVATE ${KEFF_OCCT_TARGETS} ZLIB::ZLIB)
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

if(APPLE)
    set(KEFF_ICNS ${CMAKE_CURRENT_SOURCE_DIR}/packaging/macos/keff.icns)
    set_source_files_properties(${KEFF_ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    add_executable(keff MACOSX_BUNDLE src/main.cpp ${KEFF_ICNS})
    set_target_properties(keff PROPERTIES
        OUTPUT_NAME KEFF
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/packaging/macos/Info.plist.in
        MACOSX_BUNDLE_BUNDLE_NAME KEFF
        MACOSX_BUNDLE_GUI_IDENTIFIER app.keff.KEFF
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
        MACOSX_BUNDLE_ICON_FILE keff.icns)
else()
    add_executable(keff WIN32 src/main.cpp ${APP_ICON_RC})
endif()
target_include_directories(keff PRIVATE resources)
target_link_libraries(keff PRIVATE keffapp)
if(MSVC)
    target_compile_options(keff PRIVATE /W3 /permissive- /utf-8)
    target_compile_options(keffapp PRIVATE /W3 /permissive- /utf-8)
    target_compile_options(keffcore PRIVATE /W3 /permissive- /utf-8)
endif()

if(UNIX AND NOT APPLE)
    include(GNUInstallDirs)
    install(TARGETS keff RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES packaging/linux/keff.desktop DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications)
    install(FILES packaging/linux/keff-mime.xml DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/mime/packages RENAME keff.xml)
    foreach(size 16 24 32 48 64 128 256 512)
        install(FILES packaging/linux/icons/keff-${size}.png
                DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/${size}x${size}/apps RENAME keff.png)
    endforeach()
    string(TIMESTAMP KEFF_RELEASE_DATE "%Y-%m-%d" UTC)
    set(KEFF_VERSION "${PROJECT_VERSION}")
    configure_file(packaging/linux/app.web.keff_official.KEFF.metainfo.xml.in
                   ${CMAKE_CURRENT_BINARY_DIR}/app.web.keff_official.KEFF.metainfo.xml @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/app.web.keff_official.KEFF.metainfo.xml
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/metainfo)
    install(FILES THIRD_PARTY_NOTICES.md DESTINATION share/doc/keff)
    install(FILES installer/license.txt DESTINATION share/doc/keff RENAME LICENSE.txt)
endif()

option(KEFF_BUILD_TESTS "Build the test and verification programs" ON)
if(KEFF_BUILD_TESTS)
    enable_testing()
    include(cmake/tests.cmake)
endif()
