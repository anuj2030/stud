QT += core gui widgets opengl openglwidgets
CONFIG += c++20 release warn_on

TARGET = StudV8iClone
TEMPLATE = app

INCLUDEPATH += $$PWD/src

# Optional Eigen3 detection (auto-enabled when installed)
exists(/usr/include/eigen3/Eigen/Sparse) {
    message("Eigen3 detected: enabling Eigen SimplicialLDLT / SparseLU backend")
    DEFINES += HAVE_EIGEN=1
    INCLUDEPATH += /usr/include/eigen3
} else {
    message("Eigen3 not found: using built-in C++20 sparse RCM-skyline LDL^T backend")
}

# Optional SuiteSparse detection (auto-enabled when Eigen3 + SuiteSparse installed)
exists(/usr/include/eigen3/Eigen/CholmodSupport) {
    exists(/usr/include/suitesparse/cholmod.h) {
        message("SuiteSparse detected: enabling CHOLMOD / UMFPACK backend")
        DEFINES += HAVE_SUITESPARSE=1
        INCLUDEPATH += /usr/include/suitesparse
        LIBS += -lcholmod -lumfpack
    }
}

HEADERS += \
    src/core/StructuralModel.hpp \
    src/core/StdParser.hpp \
    src/core/Solver.hpp \
    src/core/FoundationDesigner.hpp \
    src/gl/Viewport3D.hpp \
    src/ui/Theme.hpp \
    src/ui/Icons.hpp \
    src/ui/StdEditorDialog.hpp \
    src/ui/ModelDialogs.hpp \
    src/ui/MainWindow.hpp

SOURCES += \
    src/main.cpp \
    src/core/StructuralModel.cpp \
    src/core/StdParser.cpp \
    src/core/Solver.cpp \
    src/core/FoundationDesigner.cpp \
    src/gl/Viewport3D.cpp \
    src/ui/Theme.cpp \
    src/ui/StdEditorDialog.cpp \
    src/ui/ModelDialogs.cpp \
    src/ui/MainWindow.cpp

# Output neatly into build/ when invoked from there
OBJECTS_DIR = .obj
MOC_DIR = .moc
RCC_DIR = .rcc
UI_DIR = .ui
