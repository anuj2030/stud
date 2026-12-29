#include "ui/MainWindow.hpp"
#include "ui/Theme.hpp"

#include <QApplication>
#include <QSurfaceFormat>

int main(int argc, char* argv[]) {
    // Request OpenGL ES 3.0 on embedded/mobile/EGL Wayland platforms,
    // and clean depth/antialiasing buffers on desktop OpenGL.
    QSurfaceFormat fmt;
    fmt.setDepthBufferSize(24);
    fmt.setStencilBufferSize(8);
    fmt.setSamples(4);
    QSurfaceFormat::setDefaultFormat(fmt);

    QApplication app(argc, argv);
    app.setApplicationName("STUD.V8i Open");
    app.setOrganizationName("OpenStruct");

    stud::applyClassicV8iTheme(app);

    stud::MainWindow win;
    win.show();
    return app.exec();
}
