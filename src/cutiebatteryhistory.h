#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include <QDBusServiceWatcher>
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
// The energy, voltage, health, technology, and threshold fields come from
// the real battery device and may be unset on a particular device/driver.
// `points` comes from GetHistory and may be empty - UPower's persistent
// history takes time to accumulate (or may not be populated at all), so QML
// must handle an empty list.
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
	Q_PROPERTY(double percentage READ percentage NOTIFY stateChanged)
	Q_PROPERTY(QString stateString READ stateString NOTIFY stateChanged)
	// Seconds. Whichever doesn't apply to the current state (e.g.
	// timeToFull while discharging) comes back 0 - UPower only
	// estimates the one relevant to the current direction. Can also be
	// a huge/meaningless estimate when energyRate is ~0 - see energyRate.
	Q_PROPERTY(qlonglong timeToEmpty READ timeToEmpty NOTIFY stateChanged)
	Q_PROPERTY(qlonglong timeToFull READ timeToFull NOTIFY stateChanged)
	// Watts, from the real battery device (DisplayDevice doesn't
	// expose this). Instantaneous charge/discharge rate. If this is ~0
	// while charging/discharging, treat timeToEmpty/timeToFull as
	// unreliable - UPower's estimate divides by this and can produce
	// absurd results (hundreds of hours) when it's near zero.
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
	Q_PROPERTY(uint chargeStartThreshold READ chargeStartThreshold NOTIFY stateChanged)
	Q_PROPERTY(uint chargeEndThreshold READ chargeEndThreshold NOTIFY stateChanged)
	Q_PROPERTY(bool hasChargeStartThreshold READ hasChargeStartThreshold NOTIFY stateChanged)
	Q_PROPERTY(bool hasChargeEndThreshold READ hasChargeEndThreshold NOTIFY stateChanged)
	// Whether UPower is reachable right now. Backed by a
	// QDBusServiceWatcher rather than a one-off check, for the same
	// reason as CutieScreenLock::available - a plain bool getter would
	// only ever be evaluated once by a QML binding and could freeze at
	// false if UPower wasn't up yet at that exact instant.
	Q_PROPERTY(bool available READ available NOTIFY availableChanged)

    public:
	explicit BatteryHistory(QObject *parent = nullptr);

	QVariantList points() const { return m_points; }
	double percentage() const { return m_percentage; }
	QString stateString() const { return m_stateString; }
	qlonglong timeToEmpty() const { return m_timeToEmpty; }
	qlonglong timeToFull() const { return m_timeToFull; }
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
	bool hasChargeStartThreshold() const { return m_hasChargeStartThreshold; }
	bool hasChargeEndThreshold() const { return m_hasChargeEndThreshold; }
	bool available() const;

	// Refreshes both live stats and history immediately - used when a
	// page opens so it doesn't have to wait for the next timer tick.
	Q_INVOKABLE void refresh();

    Q_SIGNALS:
	void pointsChanged();
	void stateChanged();
	void availableChanged();

    private Q_SLOTS:
	void _onServiceRegistered();
	void _onServiceUnregistered();
	void _refreshLive();
	void _refreshHistory();

    private:
	QString _batteryDevicePath();

	QVariantList m_points;
	double m_percentage = 0.0;
	QString m_stateString;
	qlonglong m_timeToEmpty = 0;
	qlonglong m_timeToFull = 0;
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
	bool m_hasChargeStartThreshold = false;
	bool m_hasChargeEndThreshold = false;
	QString m_cachedBatteryPath;
	QDBusServiceWatcher *m_serviceWatcher;
	QTimer *m_liveTimer;
	QTimer *m_historyTimer;
};
