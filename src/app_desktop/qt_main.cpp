#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QTimer>

#include <algorithm>
#include <iostream>

#include "qt_main_window.h"

int main(int argc, char* argv[]) {
  QApplication app(argc, argv);
  QCoreApplication::setApplicationName("DOFS Monitoring Workstation");
  QCoreApplication::setApplicationVersion("0.2.0");

  QCommandLineParser parser;
  parser.addHelpOption();
  parser.addVersionOption();

  QCommandLineOption host_option("host", "HTTP host", "host", "127.0.0.1");
  QCommandLineOption port_option("port", "HTTP port", "port", "18080");
  QCommandLineOption refresh_option(
      "refresh-ms", "Refresh interval in milliseconds", "refresh-ms", "1000");
  QCommandLineOption rounds_option(
      "rounds", "Automatically quit after N refresh rounds", "rounds", "0");

  parser.addOption(host_option);
  parser.addOption(port_option);
  parser.addOption(refresh_option);
  parser.addOption(rounds_option);
  parser.process(app);

  dofs::app_desktop::QtDesktopOptions options;
  options.host = parser.value(host_option);
  options.port = static_cast<quint16>(parser.value(port_option).toUShort());
  options.refresh_interval_ms = parser.value(refresh_option).toInt();
  const auto rounds = parser.value(rounds_option).toInt();

  dofs::app_desktop::QtMainWindow window(options);
  window.show();
  if (rounds > 0) {
    std::cout << "HEALTH preview mode\n";
    const auto quit_after_ms = std::max(500, rounds * options.refresh_interval_ms + 250);
    QTimer::singleShot(quit_after_ms, &app, &QCoreApplication::quit);
  }
  return app.exec();
}
