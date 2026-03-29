#include "qt_main_window.h"

#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QAbstractSpinBox>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QWidget>

#include <utility>
#include <vector>

#include "qt_waveform_widget.h"

namespace dofs::app_desktop {

namespace {

QLabel* make_value_label(const QString& text = "--") {
  auto* label = new QLabel(text);
  label->setStyleSheet(
      "font-size: 24px; font-weight: 700; color: #0f172a; padding-top: 6px;");
  return label;
}

QLabel* make_stat_value_label(const QString& text = "--") {
  auto* label = new QLabel(text);
  label->setStyleSheet("font-size: 18px; font-weight: 700; color: #0f172a;");
  return label;
}

QGroupBox* make_card(const QString& title, QLabel*& value_label, const QString& accent) {
  auto* box = new QGroupBox(title);
  box->setStyleSheet(QString(
      "QGroupBox {"
      "  border: 1px solid #cbd5e1;"
      "  border-radius: 12px;"
      "  margin-top: 10px;"
      "  background: white;"
      "}"
      "QGroupBox::title {"
      "  subcontrol-origin: margin;"
      "  left: 12px;"
      "  padding: 0 6px;"
      "  color: %1;"
      "  font-weight: 600;"
      "}").arg(accent));

  auto* layout = new QVBoxLayout(box);
  value_label = make_value_label();
  layout->addWidget(value_label);
  layout->addStretch();
  return box;
}

void set_table_headers(QTableWidget* table, const QStringList& headers) {
  table->setColumnCount(headers.size());
  table->setHorizontalHeaderLabels(headers);
  table->horizontalHeader()->setStretchLastSection(true);
  table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  table->verticalHeader()->setVisible(false);
  table->setSelectionMode(QAbstractItemView::SingleSelection);
  table->setSelectionBehavior(QAbstractItemView::SelectRows);
  table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table->setAlternatingRowColors(true);
}

QTableWidgetItem* item_from(const QString& value) {
  auto* item = new QTableWidgetItem(value);
  item->setTextAlignment(Qt::AlignCenter);
  return item;
}

QString severity_color(const QString& value) {
  if (value == "critical") {
    return "#b91c1c";
  }
  if (value == "warning") {
    return "#c2410c";
  }
  return "#0f766e";
}

void tint_row(QTableWidget* table, int row, const QColor& foreground, const QColor& background) {
  for (int column = 0; column < table->columnCount(); ++column) {
    auto* cell = table->item(row, column);
    if (cell == nullptr) {
      continue;
    }
    cell->setForeground(foreground);
    cell->setBackground(background);
  }
}

QString format_us_timestamp(qint64 timestamp_us) {
  if (timestamp_us <= 0) {
    return "--";
  }
  return QDateTime::fromMSecsSinceEpoch(timestamp_us / 1000).toString("MM-dd HH:mm:ss");
}

void set_current_combo_text(QComboBox* combo, const QString& value) {
  const auto index = combo->findData(value);
  if (index >= 0) {
    combo->setCurrentIndex(index);
    return;
  }

  const auto text_index = combo->findText(value);
  if (text_index >= 0) {
    combo->setCurrentIndex(text_index);
  }
}

void set_current_combo_int(QComboBox* combo, int value) {
  const auto index = combo->findData(value);
  if (index >= 0) {
    combo->setCurrentIndex(index);
  }
}

}  // namespace

QtMainWindow::QtMainWindow(QtDesktopOptions options, QWidget* parent)
    : QMainWindow(parent), options_(std::move(options)) {
  network_ = new QNetworkAccessManager(this);
  refresh_timer_ = new QTimer(this);

  build_ui();
  refresh_all();

  connect(refresh_timer_, &QTimer::timeout, this, [this] { refresh_all(); });
  refresh_timer_->start(options_.refresh_interval_ms);
}

void QtMainWindow::build_ui() {
  setWindowTitle("DOFS Monitoring Workstation");
  resize(1560, 960);
  setStyleSheet(
      "QMainWindow { background: #f8fafc; }"
      "QGroupBox { font-weight: 600; color: #0f172a; }"
      "QComboBox, QDoubleSpinBox, QAbstractSpinBox {"
      "  background: white;"
      "  color: #0f172a;"
      "  border: 1px solid #cbd5e1;"
      "  border-radius: 8px;"
      "  padding: 6px 8px;"
      "  selection-background-color: #cfe8ff;"
      "  selection-color: #0f172a;"
      "}"
      "QComboBox QAbstractItemView {"
      "  background: white;"
      "  color: #0f172a;"
      "  selection-background-color: #dbeafe;"
      "  selection-color: #0f172a;"
      "}"
      "QAbstractSpinBox::up-button, QAbstractSpinBox::down-button {"
      "  width: 18px;"
      "}"
      "QTableWidget { background: white; border: 1px solid #e2e8f0; border-radius: 10px; }"
      "QHeaderView::section { background: #e2e8f0; color: #334155; padding: 6px; border: none; }"
      "QLabel { color: #0f172a; }");

  auto* central = new QWidget(this);
  auto* root = new QVBoxLayout(central);
  root->setContentsMargins(18, 18, 18, 18);
  root->setSpacing(14);

  auto* title = new QLabel("DOFS Monitoring Workstation");
  title->setStyleSheet("font-size: 28px; font-weight: 700; color: #0f172a;");
  auto* subtitle = new QLabel(
      "Real-time structural monitoring workspace for device status, waveform analytics and alarms");
  subtitle->setStyleSheet("font-size: 14px; color: #475569;");

  auto* title_wrap = new QVBoxLayout();
  title_wrap->addWidget(title);
  title_wrap->addWidget(subtitle);
  root->addLayout(title_wrap);

  auto* cards = new QGridLayout();
  cards->setHorizontalSpacing(12);
  cards->setVerticalSpacing(12);
  cards->addWidget(make_card("Service", service_status_value_, "#0f766e"), 0, 0);
  cards->addWidget(make_card("Devices", device_count_value_, "#0369a1"), 0, 1);
  cards->addWidget(make_card("Processed / received", throughput_value_, "#7c3aed"), 0, 2);
  cards->addWidget(make_card("Active alarms", active_alarm_value_, "#b91c1c"), 0, 3);
  root->addLayout(cards);

  auto* content = new QGridLayout();
  content->setHorizontalSpacing(14);
  content->setVerticalSpacing(14);

  auto* left_box = new QGroupBox("Device & Channel");
  auto* left_layout = new QVBoxLayout(left_box);
  auto* selector_layout = new QGridLayout();
  selector_layout->addWidget(new QLabel("Device"), 0, 0);
  device_selector_ = new QComboBox(left_box);
  selector_layout->addWidget(device_selector_, 0, 1);
  selector_layout->addWidget(new QLabel("Channel"), 1, 0);
  channel_selector_ = new QComboBox(left_box);
  selector_layout->addWidget(channel_selector_, 1, 1);
  left_layout->addLayout(selector_layout);

  device_table_ = new QTableWidget();
  set_table_headers(device_table_, {"Device", "Online", "Channels", "Sequence", "Last seen"});
  left_layout->addWidget(device_table_);
  content->addWidget(left_box, 0, 0, 2, 1);

  auto* center_box = new QGroupBox("Real-time Monitoring");
  auto* center_layout = new QVBoxLayout(center_box);
  auto* monitor_stats = new QGridLayout();
  monitor_stats->setHorizontalSpacing(16);
  monitor_stats->addWidget(new QLabel("Current device"), 0, 0);
  selected_device_value_ = make_stat_value_label();
  monitor_stats->addWidget(selected_device_value_, 0, 1);
  monitor_stats->addWidget(new QLabel("Channel"), 0, 2);
  selected_channel_value_ = make_stat_value_label();
  monitor_stats->addWidget(selected_channel_value_, 0, 3);
  monitor_stats->addWidget(new QLabel("Peak"), 1, 0);
  peak_value_label_ = make_stat_value_label();
  monitor_stats->addWidget(peak_value_label_, 1, 1);
  monitor_stats->addWidget(new QLabel("RMS"), 1, 2);
  rms_value_label_ = make_stat_value_label();
  monitor_stats->addWidget(rms_value_label_, 1, 3);
  monitor_stats->addWidget(new QLabel("Energy"), 1, 4);
  energy_value_label_ = make_stat_value_label();
  monitor_stats->addWidget(energy_value_label_, 1, 5);
  center_layout->addLayout(monitor_stats);

  waveform_widget_ = new QtWaveformWidget();
  center_layout->addWidget(waveform_widget_);
  content->addWidget(center_box, 0, 1, 2, 1);

  auto* event_box = new QGroupBox("Recent Events");
  auto* event_layout = new QVBoxLayout(event_box);
  event_table_ = new QTableWidget();
  set_table_headers(event_table_,
                    {"Time", "Device", "Channel", "Type", "Severity", "Peak", "Energy"});
  event_layout->addWidget(event_table_);

  auto* alarm_box = new QGroupBox("Recent Alarms");
  auto* alarm_layout = new QVBoxLayout(alarm_box);
  alarm_table_ = new QTableWidget();
  set_table_headers(alarm_table_,
                    {"Time", "Device", "Channel", "Type", "Status", "Severity"});
  alarm_layout->addWidget(alarm_table_);

  auto* config_box = new QGroupBox("Processing Config");
  auto* config_layout = new QGridLayout(config_box);
  auto make_spin = [config_box](double min, double max, double step, double value) {
    auto* spin = new QDoubleSpinBox(config_box);
    spin->setRange(min, max);
    spin->setDecimals(3);
    spin->setSingleStep(step);
    spin->setValue(value);
    return spin;
  };

  vibration_warning_input_ = make_spin(0.01, 1.50, 0.05, 0.60);
  vibration_critical_input_ = make_spin(0.01, 1.50, 0.05, 0.85);
  energy_warning_input_ = make_spin(0.10, 100.0, 0.5, 10.0);
  energy_critical_input_ = make_spin(0.10, 100.0, 0.5, 18.0);
  cooldown_input_ = make_spin(1.0, 10000.0, 10.0, 800.0);

  config_layout->addWidget(new QLabel("Vibration warning"), 0, 0);
  config_layout->addWidget(vibration_warning_input_, 0, 1);
  config_layout->addWidget(new QLabel("Vibration critical"), 1, 0);
  config_layout->addWidget(vibration_critical_input_, 1, 1);
  config_layout->addWidget(new QLabel("Energy warning"), 2, 0);
  config_layout->addWidget(energy_warning_input_, 2, 1);
  config_layout->addWidget(new QLabel("Energy critical"), 3, 0);
  config_layout->addWidget(energy_critical_input_, 3, 1);
  config_layout->addWidget(new QLabel("Cooldown ms"), 4, 0);
  config_layout->addWidget(cooldown_input_, 4, 1);

  apply_button_ = new QPushButton("Apply config");
  apply_button_->setStyleSheet(
      "QPushButton { background: #0f766e; color: white; padding: 8px 14px; "
      "border-radius: 8px; font-weight: 600; }");
  config_state_value_ = new QLabel("Ready");
  config_state_value_->setStyleSheet("color: #475569; font-size: 13px;");
  config_layout->addWidget(apply_button_, 5, 0, 1, 2);
  config_layout->addWidget(config_state_value_, 6, 0, 1, 2);

  auto* right_layout = new QVBoxLayout();
  right_layout->addWidget(event_box, 2);
  right_layout->addWidget(alarm_box, 2);
  right_layout->addWidget(config_box, 1);

  auto* right_container = new QWidget();
  right_container->setLayout(right_layout);
  content->addWidget(right_container, 0, 2, 2, 1);

  content->setColumnStretch(0, 2);
  content->setColumnStretch(1, 3);
  content->setColumnStretch(2, 3);
  root->addLayout(content, 1);
  setCentralWidget(central);

  footer_endpoint_value_ = new QLabel(
      QString("Endpoint: http://%1:%2").arg(options_.host).arg(options_.port), this);
  footer_refresh_value_ = new QLabel("Last refresh: --", this);
  footer_message_value_ = new QLabel("Ready", this);
  footer_message_value_->setStyleSheet("color: #475569;");

  statusBar()->addWidget(footer_endpoint_value_, 1);
  statusBar()->addPermanentWidget(footer_refresh_value_);
  statusBar()->addPermanentWidget(footer_message_value_);

  connect(apply_button_, &QPushButton::clicked, this, [this] { post_config(); });
  connect(device_selector_, &QComboBox::currentTextChanged, this, [this](const QString&) {
    const auto device_id = selected_device_id();
    if (manual_channel_device_id_ != device_id) {
      set_manual_channel_selection(device_id, false);
    }
    const auto channels = device_channels_.find(device_id);
    if (channels != device_channels_.end()) {
      rebuild_channel_selector(channels->second);
    }
    refresh_waveform();
  });
  connect(channel_selector_, &QComboBox::currentIndexChanged, this, [this](int) {
    refresh_waveform();
  });
  connect(channel_selector_, &QComboBox::activated, this, [this](int) {
    set_manual_channel_selection(selected_device_id(), true);
    footer_message_value_->setText(
        QString("Pinned channel %1 for %2")
            .arg(channel_selector_->currentText(), selected_device_id()));
  });
  connect(device_table_, &QTableWidget::cellClicked, this, [this](int row, int) {
    if (device_table_->item(row, 0) != nullptr) {
      const auto device_id = device_table_->item(row, 0)->text();
      set_manual_channel_selection(device_id, false);
      set_current_combo_text(device_selector_, device_id);
      footer_message_value_->setText(
          QString("Selected device %1").arg(device_id));
    }
  });
  connect(event_table_, &QTableWidget::cellClicked, this, [this](int row, int) {
    if (event_table_->item(row, 1) != nullptr) {
      const auto device_id = event_table_->item(row, 1)->text();
      set_manual_channel_selection(device_id, true);
      set_current_combo_text(device_selector_, device_id);
    }
    if (event_table_->item(row, 2) != nullptr) {
      set_current_combo_int(channel_selector_, event_table_->item(row, 2)->text().toInt());
    }
    footer_message_value_->setText("Jumped to waveform source from event");
  });
  connect(alarm_table_, &QTableWidget::cellClicked, this, [this](int row, int) {
    if (alarm_table_->item(row, 1) != nullptr) {
      const auto device_id = alarm_table_->item(row, 1)->text();
      set_manual_channel_selection(device_id, true);
      set_current_combo_text(device_selector_, device_id);
    }
    if (alarm_table_->item(row, 2) != nullptr) {
      set_current_combo_int(channel_selector_, alarm_table_->item(row, 2)->text().toInt());
    }
    footer_message_value_->setText("Jumped to waveform source from alarm");
  });
}

void QtMainWindow::refresh_all() {
  request_json("/health", [this](const QJsonObject& object) { update_health(object); });
  request_json("/metrics", [this](const QJsonObject& object) { update_metrics(object); });
  request_json("/devices", [this](const QJsonObject& object) { update_devices(object); });
  request_json("/events", [this](const QJsonObject& object) { update_events(object); });
  request_json("/alarms", [this](const QJsonObject& object) { update_alarms(object); });
}

void QtMainWindow::refresh_waveform() {
  const auto device_id = selected_device_id();
  if (device_id.isEmpty()) {
    waveform_widget_->setSeries({});
    selected_device_value_->setText("--");
    selected_channel_value_->setText("--");
    peak_value_label_->setText("--");
    rms_value_label_->setText("--");
    energy_value_label_->setText("--");
    return;
  }

  QUrlQuery query;
  query.addQueryItem("device_id", device_id);
  query.addQueryItem("channel",
                     QString::number(channel_selector_->currentData().toInt()));
  query.addQueryItem("limit", "1024");
  request_json("/waveform?" + query.toString(QUrl::FullyEncoded),
               [this](const QJsonObject& object) { update_waveform(object); });
}

void QtMainWindow::rebuild_channel_selector(int channel_count) {
  const QSignalBlocker blocker(channel_selector_);
  const auto previous_channel = channel_selector_->currentData().toInt();
  channel_selector_->clear();
  for (int channel = 0; channel < channel_count; ++channel) {
    channel_selector_->addItem(QString("CH-%1").arg(channel), channel);
  }
  if (channel_count > 0) {
    channel_selector_->setCurrentIndex(std::clamp(previous_channel, 0, channel_count - 1));
  }
}

QString QtMainWindow::selected_device_id() const {
  const auto current_value = device_selector_->currentData().toString();
  if (!current_value.isEmpty()) {
    return current_value;
  }
  return device_selector_->currentText();
}

void QtMainWindow::set_manual_channel_selection(const QString& device_id, bool enabled) {
  has_manual_channel_selection_ = enabled && !device_id.isEmpty();
  manual_channel_device_id_ = has_manual_channel_selection_ ? device_id : QString();
}

bool QtMainWindow::should_preserve_manual_channel(const QString& device_id) const {
  return has_manual_channel_selection_ && manual_channel_device_id_ == device_id;
}

void QtMainWindow::request_json(
    const QString& path, const std::function<void(const QJsonObject&)>& on_success) {
  QNetworkRequest request(QUrl(endpoint(path)));
  auto* reply = network_->get(request);
  connect(reply, &QNetworkReply::finished, this, [this, reply, on_success, path] {
    if (reply->error() != QNetworkReply::NoError) {
      if (path == "/health") {
        service_status_value_->setText("Offline");
        service_status_value_->setStyleSheet(
            "font-size: 24px; font-weight: 700; color: #b91c1c; padding-top: 6px;");
      }
      footer_message_value_->setText(
          QString("Request failed: %1").arg(reply->errorString()));
      reply->deleteLater();
      return;
    }

    const auto document = QJsonDocument::fromJson(reply->readAll());
    if (document.isObject()) {
      on_success(document.object());
      footer_refresh_value_->setText(
          QString("Last refresh: %1")
              .arg(QDateTime::currentDateTime().toString("HH:mm:ss")));
      footer_message_value_->setText(QString("Updated %1").arg(path.section('?', 0, 0)));
    }
    reply->deleteLater();
  });
}

void QtMainWindow::post_config() {
  QJsonObject payload;
  payload["vibration_warning"] = vibration_warning_input_->value();
  payload["vibration_critical"] = vibration_critical_input_->value();
  payload["energy_warning"] = energy_warning_input_->value();
  payload["energy_critical"] = energy_critical_input_->value();
  payload["cooldown_ms"] = cooldown_input_->value();

  QNetworkRequest request(QUrl(endpoint("/config")));
  request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
  apply_button_->setEnabled(false);
  config_state_value_->setText("Applying...");

  auto* reply = network_->post(request, QJsonDocument(payload).toJson(QJsonDocument::Compact));
  connect(reply, &QNetworkReply::finished, this, [this, reply] {
    apply_button_->setEnabled(true);
    if (reply->error() == QNetworkReply::NoError) {
      config_state_value_->setText("Config updated");
      footer_message_value_->setText("Processing config updated");
      refresh_all();
    } else {
      config_state_value_->setText("Config update failed");
      footer_message_value_->setText(
          QString("Config update failed: %1").arg(reply->errorString()));
    }
    reply->deleteLater();
  });
}

void QtMainWindow::update_health(const QJsonObject& object) {
  const auto status = object.value("status").toString("offline");
  service_status_value_->setText(status);
  service_status_value_->setStyleSheet(QString(
      "font-size: 24px; font-weight: 700; color: %1; padding-top: 6px;")
                                           .arg(status == "ok" ? "#0f766e" : "#b91c1c"));
  device_count_value_->setText(QString::number(object.value("device_count").toInt()));
}

void QtMainWindow::update_metrics(const QJsonObject& object) {
  const auto processed = object.value("frames_processed").toInt();
  const auto received = object.value("frames_received").toInt();
  const auto invalid = object.value("invalid_frames").toInt();
  const auto active_alarms = object.value("active_alarms").toInt();

  throughput_value_->setText(QString("%1 / %2").arg(processed).arg(received));
  active_alarm_value_->setText(QString::number(active_alarms));
  active_alarm_value_->setStyleSheet(QString(
      "font-size: 24px; font-weight: 700; color: %1; padding-top: 6px;")
                                          .arg(active_alarms > 0 ? "#b91c1c" : "#0f766e"));
  footer_message_value_->setText(QString("Invalid frames: %1").arg(invalid));
}

void QtMainWindow::update_devices(const QJsonObject& object) {
  const auto devices = object.value("devices").toArray();
  const auto previous_device = selected_device_id();

  device_channels_.clear();
  device_table_->setRowCount(devices.size());
  {
    const QSignalBlocker blocker(device_selector_);
    device_selector_->clear();

    for (int row = 0; row < devices.size(); ++row) {
      const auto item = devices[row].toObject();
      const auto device_id = item.value("device_id").toString();
      const auto online = item.value("online").toBool();
      const auto channel_count = item.value("channel_count").toInt();

      device_channels_[device_id] = channel_count;
      device_selector_->addItem(device_id, device_id);

      device_table_->setItem(row, 0, item_from(device_id));
      device_table_->setItem(row, 1, item_from(online ? "Yes" : "No"));
      device_table_->setItem(row, 2, item_from(QString::number(channel_count)));
      device_table_->setItem(row, 3,
                             item_from(QString::number(item.value("last_sequence").toInt())));
      device_table_->setItem(
          row, 4,
          item_from(format_us_timestamp(item.value("last_seen_at").toVariant().toLongLong())));
      tint_row(device_table_,
               row,
               QColor(online ? "#0f172a" : "#64748b"),
               QColor(online ? "#ecfeff" : "#f8fafc"));
    }

    if (!previous_device.isEmpty()) {
      set_current_combo_text(device_selector_, previous_device);
    }
    if (device_selector_->currentIndex() < 0 && device_selector_->count() > 0) {
      device_selector_->setCurrentIndex(0);
    }
  }

  const auto selected = selected_device_id();
  const auto channels = device_channels_.find(selected);
  if (channels != device_channels_.end()) {
    rebuild_channel_selector(channels->second);
  } else {
    rebuild_channel_selector(0);
  }

  for (int row = 0; row < device_table_->rowCount(); ++row) {
    if (device_table_->item(row, 0) != nullptr &&
        device_table_->item(row, 0)->text() == selected) {
      device_table_->selectRow(row);
      break;
    }
  }

  refresh_waveform();
}

void QtMainWindow::update_events(const QJsonObject& object) {
  const auto events = object.value("events").toArray();
  const auto current_device = selected_device_id();
  bool has_current_device_event = false;
  int suggested_channel = channel_selector_->currentData().toInt();
  event_table_->setRowCount(events.size());
  for (int row = 0; row < events.size(); ++row) {
    const auto item = events[row].toObject();
    const auto severity = item.value("severity").toString();
    const auto event_device = item.value("device_id").toString();
    const auto event_channel = item.value("channel_no").toInt();
    event_table_->setItem(
        row, 0,
        item_from(format_us_timestamp(item.value("started_at").toVariant().toLongLong())));
    event_table_->setItem(row, 1, item_from(event_device));
    event_table_->setItem(row, 2, item_from(QString::number(event_channel)));
    event_table_->setItem(row, 3, item_from(item.value("event_type").toString()));
    event_table_->setItem(row, 4, item_from(severity));
    event_table_->setItem(row, 5,
                          item_from(QString::number(item.value("peak_value").toDouble(), 'f', 3)));
    event_table_->setItem(
        row, 6, item_from(QString::number(item.value("energy_value").toDouble(), 'f', 3)));
    tint_row(event_table_,
             row,
             QColor(severity_color(severity)),
             QColor(severity == "critical" ? "#fef2f2" : "#fff7ed"));

    if (!current_device.isEmpty() && event_device == current_device && !has_current_device_event) {
      suggested_channel = event_channel;
      has_current_device_event = true;
    }
  }

  if (has_current_device_event && channel_selector_->count() > suggested_channel &&
      !should_preserve_manual_channel(current_device)) {
    const QSignalBlocker blocker(channel_selector_);
    set_current_combo_int(channel_selector_, suggested_channel);
    refresh_waveform();
  }
}

void QtMainWindow::update_alarms(const QJsonObject& object) {
  const auto alarms = object.value("alarms").toArray();
  alarm_table_->setRowCount(alarms.size());
  for (int row = 0; row < alarms.size(); ++row) {
    const auto item = alarms[row].toObject();
    const auto severity = item.value("severity").toString();
    const auto status = item.value("status").toString();
    alarm_table_->setItem(
        row, 0,
        item_from(format_us_timestamp(item.value("changed_at").toVariant().toLongLong())));
    alarm_table_->setItem(row, 1, item_from(item.value("device_id").toString()));
    alarm_table_->setItem(row, 2, item_from(QString::number(item.value("channel_no").toInt())));
    alarm_table_->setItem(row, 3, item_from(item.value("event_type").toString()));
    alarm_table_->setItem(row, 4, item_from(status));
    alarm_table_->setItem(row, 5, item_from(severity));
    tint_row(alarm_table_,
             row,
             QColor(status == "recovered" ? "#0f766e" : severity_color(severity)),
             QColor(status == "recovered" ? "#ecfdf5" : "#fef2f2"));
  }
}

void QtMainWindow::update_waveform(const QJsonObject& object) {
  if (object.value("status").toString() != "ok") {
    footer_message_value_->setText(object.value("message").toString("waveform unavailable"));
    return;
  }

  std::vector<float> samples;
  const auto sample_array = object.value("samples").toArray();
  samples.reserve(sample_array.size());
  for (const auto& sample : sample_array) {
    samples.push_back(static_cast<float>(sample.toDouble()));
  }

  waveform_widget_->setSeries(std::move(samples));
  selected_device_value_->setText(object.value("device_id").toString());
  selected_channel_value_->setText(
      QString("CH-%1").arg(object.value("channel_no").toInt()));
  peak_value_label_->setText(
      QString::number(object.value("peak_value").toDouble(), 'f', 3));
  rms_value_label_->setText(
      QString::number(object.value("rms_value").toDouble(), 'f', 3));
  energy_value_label_->setText(
      QString::number(object.value("energy_value").toDouble(), 'f', 3));
}

QString QtMainWindow::endpoint(const QString& path) const {
  return QString("http://%1:%2%3").arg(options_.host).arg(options_.port).arg(path);
}

}  // namespace dofs::app_desktop
