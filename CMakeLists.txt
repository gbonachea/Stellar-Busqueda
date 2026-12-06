cmake_minimum_required(VERSION 3.22)
project(StellarBusqueda VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets)
find_package(SQLite3 3.24 REQUIRED)

set(SOURCES
    src/main.cpp
    src/mainwindow.cpp
    src/filesearcher.cpp
    src/fileindex.cpp
    src/queryparser.cpp
    src/previewwidget.cpp
    src/visuals.cpp
)

set(HEADERS
    src/searchresult.h
    src/mainwindow.h
    src/filesearcher.h
    src/fileindex.h
    src/queryparser.h
    src/previewwidget.h
    src/visuals.h
)

set(RESOURCES
    resources.qrc
)

add_executable(stellarbusqueda ${SOURCES} ${HEADERS} ${RESOURCES})

target_link_libraries(stellarbusqueda PRIVATE
    Qt6::Widgets
    SQLite::SQLite3
)

target_include_directories(stellarbusqueda PRIVATE ${CMAKE_SOURCE_DIR}/src)

set_target_properties(stellarbusqueda PROPERTIES
    BUILD_RPATH "$ORIGIN/lib"
)
