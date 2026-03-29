#pragma once

#include <functional>
#include <map>

#include <QJsonObject>
#include <QMainWindow>
#include <QString>
#include <QtGlobal>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QNetworkAccessManager;
class QPushButton;
class QWidget;
class QTableWidget;
class QTimer;

namespace dofs::app_desktop {

class QtWaveformWidget;

struct QtDesktopOptions {
  QString host = "127.0.0.1";
  quint16 port = 18080;
  int refresh_interval_ms = 1000;
};

class QtMainWindow : public QMainWindow {
 public:
  explicit QtMainWindow(QtDesktopOptions options, QWidget* parent = nullptr);

 private:
  void build_ui();
  void refresh_all();
  void refresh_waveform();
  void rebuild_channel_selector(int channel_count);
  QString selected_device_id() const;
  void set_manual_channel_selection(const QString& device_id, bool enabled);
  bool should_preserve_manual_channel(const QString& device_id) const;
  void request_json(const QString& path,
                    const std::function<void(const QJsonObject&)>& on_success);
  void post_config();
  void update_health(const QJsonObject& object);
  void update_metrics(const QJsonObject& object);
  void update_devices(const QJsonObject& object);
  void update_events(const QJsonObject& object);
  void update_alarms(const QJsonObject& object);
  void update_waveform(const QJsonObject& object);
  QString endpoint(const QString& path) const;

  QtDesktopOptions options_;
  QNetworkAccessManager* network_ = nullptr;
  QTimer* refresh_timer_ = nullptr;

  QLabel* service_status_value_ = nullptr;
  QLabel* device_count_value_ = nullptr;
  QLabel* throughput_value_ = nullptr;
  QLabel* active_alarm_value_ = nullptr;
  QLabel* config_state_value_ = nullptr;
  QLabel* footer_endpoint_value_ = nullptr;
  QLabel* footer_refresh_value_ = nullptr;
  QLabel* footer_message_value_ = nullptr;
  QLabel* selected_device_value_ = nullptr;
  QLabel* selected_channel_value_ = nullptr;
  QLabel* peak_value_label_ = nullptr;
  QLabel* rms_value_label_ = nullptr;
  QLabel* energy_value_label_ = nullptr;

  QComboBox* device_selector_ = nullptr;
  QComboBox* channel_selector_ = nullptr;
  QTableWidget* device_table_ = nullptr;
  QTableWidget* event_table_ = nullptr;
  QTableWidget* alarm_table_ = nullptr;
  QtWaveformWidget* waveform_widget_ = nullptr;

  QDoubleSpinBox* vibration_warning_input_ = nullptr;
  QDoubleSpinBox* vibration_critical_input_ = nullptr;
  QDoubleSpinBox* energy_warning_input_ = nullptr;
  QDoubleSpinBox* energy_critical_input_ = nullptr;
  QDoubleSpinBox* cooldown_input_ = nullptr;
  QPushButton* apply_button_ = nullptr;

  std::map<QString, int> device_channels_;
  bool has_manual_channel_selection_ = false;
  QString manual_channel_device_id_;
};

}  // namespace dofs::app_desktop
