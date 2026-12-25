#include "MainWindow.hpp"

#include <QApplication>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("Remote-Sensing Studio");
    app.setApplicationVersion("2.0.0");

    rmtsensing::gui::MainWindow window;
    window.show();
    return app.exec();
}
