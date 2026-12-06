// This file is part of Projecteur - https://github.com/jahnf/projecteur
// - See LICENSE.md and README.md
#pragma once

#include "devicescan.h"

#include <QWidget>

class QComboBox;
class Settings;
class Spotlight;

// -------------------------------------------------------------------------------------------------
/// Page for assigning a preset to each button of the connected device.
/// The preset of the front button is also the default preset.
class DevicesWidget : public QWidget
{
  Q_OBJECT

public:
  explicit DevicesWidget(Settings* settings, Spotlight* spotlight, QWidget* parent = nullptr);
  DeviceId currentDeviceId() const;

signals:
  void currentDeviceChanged(const DeviceId&);

private:
  QWidget* createDisconnectedStateWidget();
  void createDeviceComboBox(Spotlight* spotlight);
  QWidget* createDevicesWidget(Settings* settings);

  QComboBox* m_devicesCombo = nullptr;
};
