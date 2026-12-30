cmake_minimum_required(VERSION 3.16)
project(cutie-photos VERSION 1.0 LANGUAGES CXX)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(GNUInstallDirs)
include(CTest)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Quick Qml)

qt_standard_project_setup()

add_library(cutie-photos-core STATIC
    src/editstate.h
    src/exifparser.h
    src/exifparser.cpp
    src/imagepipeline.h
    src/imagepipeline.cpp
    src/photomodel.h
    src/photomodel.cpp
    src/photoeditor.h
    src/photoeditor.cpp
)

target_include_directories(cutie-photos-core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(cutie-photos-core PUBLIC
    Qt::Core
    Qt::Gui
    Qt::Quick
    Qt::Qml
)

qt_add_resources(APP_RESOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/qml/qml.qrc
)

qt_add_executable(cutie-photos
    src/main.cpp
    ${APP_RESOURCES}
)

target_link_libraries(cutie-photos PRIVATE
    cutie-photos-core
)

install(TARGETS cutie-photos RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES cutie-photos.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
install(FILES cutie-photos.svg DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(tst_cutie_photos
        tests/tst_cutie_photos.cpp
    )
    target_link_libraries(tst_cutie_photos PRIVATE
        cutie-photos-core
        Qt::Test
    )
    add_test(NAME tst_cutie_photos COMMAND tst_cutie_photos)
    set_tests_properties(tst_cutie_photos PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
endif()
