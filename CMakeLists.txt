cmake_minimum_required(VERSION 3.16)
project(cutie-photos VERSION 1.0 LANGUAGES CXX)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(GNUInstallDirs)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Quick Qml)

qt_standard_project_setup()

set(cutie-photos_SOURCES
    src/main.cpp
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

qt_add_resources(APP_RESOURCES
    ${CMAKE_SOURCE_DIR}/src/qml/qml.qrc
)

qt_add_executable(cutie-photos ${cutie-photos_SOURCES} ${APP_RESOURCES})

target_include_directories(cutie-photos PUBLIC src)

target_link_libraries(cutie-photos PUBLIC
    Qt::Core
    Qt::Gui
    Qt::Quick
    Qt::Qml
)

install(TARGETS cutie-photos RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES cutie-photos.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
install(FILES cutie-photos.svg DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
