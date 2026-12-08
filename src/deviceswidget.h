// This file is part of Swiftpoint Presenter - https://github.com/Zeanon/Swiftpoint-Presenter
// - See LICENSE.md and README.md
#pragma once

#include "devicescan.h"

#include <QWidget>

#include <functional>

class QComboBox;
class QLabel;
class QPushButton;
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
  /// Resets the settings of the selected device. Shown in the button box of the preferences.
  QPushButton* defaultsButton() const { return m_defaultsButton; }
  /// Provider for the battery level of a device in percent, -1 if unknown.
  void setBatteryLevelProvider(std::function<int(const DeviceId&)> provider);
  void updateBattery();

signals:
  void currentDeviceChanged(const DeviceId&);

private:
  QWidget* createDisconnectedStateWidget();
  void createDeviceComboBox(Spotlight* spotlight);
  QWidget* createDevicesWidget(Settings* settings);
  /// Enabled only if the selected device has something to reset.
  void updateDefaultsButton(Settings* settings);

  QComboBox* m_devicesCombo = nullptr;
  QPushButton* m_defaultsButton = nullptr;
  QLabel* m_batteryIcon = nullptr;
  QLabel* m_batteryLabel = nullptr;
  std::function<int(const DeviceId&)> m_batteryLevel;
};
