#include "qt_waveform_widget.h"

#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QPen>

#include <algorithm>
#include <cmath>

namespace dofs::app_desktop {

QtWaveformWidget::QtWaveformWidget(QWidget* parent) : QWidget(parent) {
  setMinimumHeight(180);
}

void QtWaveformWidget::setSeries(std::vector<float> values) {
  values_ = std::move(values);
  update();
}

void QtWaveformWidget::generateDemoSeries(int phase) {
  std::vector<float> values;
  values.reserve(180);
  for (int index = 0; index < 180; ++index) {
    const auto angle = static_cast<float>(index + phase) * 0.09F;
    auto sample = 0.55F * std::sin(angle) + 0.22F * std::sin(angle * 3.0F);
    if (index > 70 && index < 90) {
      sample += 0.35F;
    }
    values.push_back(sample);
  }
  setSeries(std::move(values));
}

void QtWaveformWidget::paintEvent(QPaintEvent* event) {
  Q_UNUSED(event);

  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.fillRect(rect(), QColor(248, 250, 252));

  const QRectF area = rect().adjusted(10, 10, -10, -10);
  painter.setPen(QPen(QColor(203, 213, 225), 1.0));
  painter.drawRoundedRect(area, 8.0, 8.0);

  if (values_.empty()) {
    painter.setPen(QColor(100, 116, 139));
    painter.drawText(area, Qt::AlignCenter, "Waveform preview");
    return;
  }

  painter.setPen(QPen(QColor(226, 232, 240), 1.0, Qt::DashLine));
  painter.drawLine(QPointF(area.left(), area.center().y()),
                   QPointF(area.right(), area.center().y()));

  QPainterPath path;
  const auto usable_width = area.width();
  const auto usable_height = area.height();
  const auto center_y = area.center().y();

  for (std::size_t index = 0; index < values_.size(); ++index) {
    const auto x = area.left() +
                   usable_width * static_cast<double>(index) /
                       static_cast<double>(std::max<std::size_t>(1, values_.size() - 1));
    const auto y = center_y - static_cast<double>(values_[index]) * usable_height * 0.42;
    if (index == 0) {
      path.moveTo(x, y);
    } else {
      path.lineTo(x, y);
    }
  }

  painter.setPen(QPen(QColor(15, 118, 110), 2.0));
  painter.drawPath(path);
}

}  // namespace dofs::app_desktop
