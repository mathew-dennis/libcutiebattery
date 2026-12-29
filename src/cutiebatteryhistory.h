#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include <QTimer>

// Battery state, read from UPower over D-Bus. Registered directly via
// QML_ELEMENT/QML_SINGLETON (Qt6 automatic registration) - no manual
// plugin.cpp/registerTypes, same as CutieScreenLock.
//
// Unlike libcutiescreenlock, there is no separate privileged core library
// here: UPower is already the system-wide authority, so this is a plain
// D-Bus client with nothing else for a host process to link directly.
// That's why this repo ships a single qml6-module-cutiebattery package
// instead of libcutiescreenlock's lib/-dev/qml6-module split.
//
// `percentage`/`stateString` come from UPower's aggregate display device.
// The other values come from the real battery device and are 0 (or
// "Unknown") when the device/driver doesn't report them.
// `points` is cleaned and sorted oldest first. It may be empty, because
// UPower takes time to accumulate history.
//
// Live properties (percentage/state/time/power) and history are refreshed
// on two separate timers: live stats every 5s since they're cheap single
// D-Bus property reads, history every 60s since GetHistory is heavier and
// doesn't change meaningfully on a 5s cadence anyway.
//
// import Cutie.Battery
// BatteryHistory.points
class BatteryHistory : public QObject {
	Q_OBJECT
	QML_ELEMENT
	QML_SINGLETON

	Q_PROPERTY(QVariantList points READ points NOTIFY pointsChanged)
	// The same samples as 0..1 values, for simple graphs.
	Q_PROPERTY(QList<double> levels READ levels NOTIFY pointsChanged)
	Q_PROPERTY(double percentage READ percentage NOTIFY stateChanged)
	Q_PROPERTY(QString stateString READ stateString NOTIFY stateChanged)
	// Seconds until full while charging, otherwise until empty.
	// 0 means there is no usable estimate.
	Q_PROPERTY(qlonglong timeRemaining READ timeRemaining NOTIFY stateChanged)
	// Charge/discharge rate in watts.
	Q_PROPERTY(double energyRate READ energyRate NOTIFY stateChanged)
	Q_PROPERTY(double energy READ energy NOTIFY stateChanged)
	Q_PROPERTY(double voltage READ voltage NOTIFY stateChanged)
	// Percent, from the real battery device. This is UPower's own
	// EnergyFull/EnergyFullDesign ratio - battery health/wear, not
	// current charge.
	Q_PROPERTY(double capacity READ capacity NOTIFY stateChanged)
	Q_PROPERTY(double energyFull READ energyFull NOTIFY stateChanged)
	Q_PROPERTY(double energyFullDesign READ energyFullDesign NOTIFY stateChanged)
	Q_PROPERTY(QString technology READ technology NOTIFY stateChanged)
	Q_PROPERTY(double voltageMinDesign READ voltageMinDesign NOTIFY stateChanged)
	// Percent, 0 when unavailable.
	Q_PROPERTY(uint chargeStartThreshold READ chargeStartThreshold NOTIFY stateChanged)
	Q_PROPERTY(uint chargeEndThreshold READ chargeEndThreshold NOTIFY stateChanged)

    public:
	explicit BatteryHistory(QObject *parent = nullptr);

	QVariantList points() const { return m_points; }
	QList<double> levels() const;
	double percentage() const { return m_percentage; }
	QString stateString() const { return m_stateString; }
	qlonglong timeRemaining() const { return m_timeRemaining; }
	double energyRate() const { return m_energyRate; }
	double energy() const { return m_energy; }
	double voltage() const { return m_voltage; }
	double capacity() const { return m_capacity; }
	double energyFull() const { return m_energyFull; }
	double energyFullDesign() const { return m_energyFullDesign; }
	QString technology() const { return m_technology; }
	double voltageMinDesign() const { return m_voltageMinDesign; }
	uint chargeStartThreshold() const { return m_chargeStartThreshold; }
	uint chargeEndThreshold() const { return m_chargeEndThreshold; }

	// Refreshes both live stats and history immediately - used when a
	// page opens so it doesn't have to wait for the next timer tick.
	Q_INVOKABLE void refresh();

    Q_SIGNALS:
	void pointsChanged();
	void stateChanged();

    private Q_SLOTS:
	void _refreshLive();
	void _refreshHistory();

    private:
	QString _batteryDevicePath();

	QVariantList m_points;
	double m_percentage = 0.0;
	QString m_stateString;
	qlonglong m_timeRemaining = 0;
	double m_energyRate = 0.0;
	double m_energy = 0.0;
	double m_voltage = 0.0;
	double m_capacity = 0.0;
	double m_energyFull = 0.0;
	double m_energyFullDesign = 0.0;
	QString m_technology = QStringLiteral("Unknown");
	double m_voltageMinDesign = 0.0;
	uint m_chargeStartThreshold = 0;
	uint m_chargeEndThreshold = 0;
	QString m_cachedBatteryPath;
	QTimer *m_liveTimer;
	QTimer *m_historyTimer;
};
