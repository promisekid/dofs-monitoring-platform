#pragma once

#include <QWidget>

#include <vector>

namespace dofs::app_desktop {

class QtWaveformWidget : public QWidget {
 public:
  explicit QtWaveformWidget(QWidget* parent = nullptr);

  void setSeries(std::vector<float> values);
  void generateDemoSeries(int phase);

 protected:
  void paintEvent(QPaintEvent* event) override;

 private:
  std::vector<float> values_;
};

}  // namespace dofs::app_desktop
