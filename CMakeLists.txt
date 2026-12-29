cmake_minimum_required(VERSION 3.16)
project(StudV8iClone VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets)

option(USE_EIGEN "Use Eigen3 sparse solver when available" ON)
option(USE_SUITESPARSE "Use SuiteSparse (CHOLMOD/UMFPACK) when available" ON)

set(SOLVER_DEFS "")
set(SOLVER_LIBS "")
set(SOLVER_INCLUDES "")

if(USE_EIGEN)
    find_package(Eigen3 3.4 QUIET NO_MODULE)
    if(Eigen3_FOUND)
        message(STATUS "Eigen3 found: enabling Eigen::SimplicialLDLT / SparseLU backend")
        list(APPEND SOLVER_DEFS HAVE_EIGEN=1)
        list(APPEND SOLVER_LIBS Eigen3::Eigen)
    else()
        message(STATUS "Eigen3 not found: using built-in C++20 sparse skyline LDL^T backend")
    endif()
endif()

if(USE_SUITESPARSE AND Eigen3_FOUND)
    find_path(SUITESPARSE_INCLUDE_DIR cholmod.h PATH_SUFFIXES suitesparse)
    find_library(CHOLMOD_LIBRARY cholmod)
    find_library(UMFPACK_LIBRARY umfpack)
    if(SUITESPARSE_INCLUDE_DIR AND CHOLMOD_LIBRARY AND UMFPACK_LIBRARY)
        message(STATUS "SuiteSparse found: enabling CHOLMOD/UMFPACK backend")
        list(APPEND SOLVER_DEFS HAVE_SUITESPARSE=1)
        list(APPEND SOLVER_INCLUDES ${SUITESPARSE_INCLUDE_DIR})
        list(APPEND SOLVER_LIBS ${CHOLMOD_LIBRARY} ${UMFPACK_LIBRARY})
    endif()
endif()

set(CORE_SOURCES
    src/core/StructuralModel.hpp
    src/core/StructuralModel.cpp
    src/core/StdParser.hpp
    src/core/StdParser.cpp
    src/core/Solver.hpp
    src/core/Solver.cpp
    src/core/FoundationDesigner.hpp
    src/core/FoundationDesigner.cpp
)

add_executable(StudV8iClone
    src/main.cpp
    ${CORE_SOURCES}
    src/gl/Viewport3D.hpp
    src/gl/Viewport3D.cpp
    src/ui/Theme.hpp
    src/ui/Theme.cpp
    src/ui/Icons.hpp
    src/ui/StdEditorDialog.hpp
    src/ui/StdEditorDialog.cpp
    src/ui/ModelDialogs.hpp
    src/ui/ModelDialogs.cpp
    src/ui/MainWindow.hpp
    src/ui/MainWindow.cpp
)

target_include_directories(StudV8iClone PRIVATE src ${SOLVER_INCLUDES})
target_compile_definitions(StudV8iClone PRIVATE ${SOLVER_DEFS})
target_link_libraries(StudV8iClone PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::OpenGL
    Qt6::OpenGLWidgets
    ${SOLVER_LIBS}
)

if(UNIX AND NOT ANDROID)
    install(TARGETS StudV8iClone RUNTIME DESTINATION bin)
endif()

enable_testing()
add_executable(solver_tests
    tests/solver_tests.cpp
    ${CORE_SOURCES}
)
target_include_directories(solver_tests PRIVATE src ${SOLVER_INCLUDES})
target_compile_definitions(solver_tests PRIVATE ${SOLVER_DEFS})
target_link_libraries(solver_tests PRIVATE ${SOLVER_LIBS})
add_test(NAME solver_tests COMMAND solver_tests)
