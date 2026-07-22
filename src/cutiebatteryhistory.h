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
// `percentage`/`stateString` come from UPower's live device properties and
// are always available. `points` comes from GetHistory and may be empty -
// UPower's persistent history takes time to accumulate (or may not be
// populated at all depending on config) - so QML must not assume it has
// data and should show percentage/state regardless.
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
	// estimates the one relevant to the current direction.
	Q_PROPERTY(qlonglong timeToEmpty READ timeToEmpty NOTIFY stateChanged)
	Q_PROPERTY(qlonglong timeToFull READ timeToFull NOTIFY stateChanged)
	// Watts, from the real battery device (DisplayDevice doesn't
	// expose this). Instantaneous charge/discharge rate.
	Q_PROPERTY(double energyRate READ energyRate NOTIFY stateChanged)
	// Percent, from the real battery device. This is UPower's own
	// EnergyFull/EnergyFullDesign ratio - battery health/wear, not
	// current charge.
	Q_PROPERTY(double capacity READ capacity NOTIFY stateChanged)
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
	double capacity() const { return m_capacity; }
	bool available() const;

	Q_INVOKABLE void refresh();

    Q_SIGNALS:
	void pointsChanged();
	void stateChanged();
	void availableChanged();

    private Q_SLOTS:
	void _onServiceRegistered();
	void _onServiceUnregistered();

    private:
	QVariantList m_points;
	double m_percentage = 0.0;
	QString m_stateString;
	qlonglong m_timeToEmpty = 0;
	qlonglong m_timeToFull = 0;
	double m_energyRate = 0.0;
	double m_capacity = 0.0;
	QDBusServiceWatcher *m_serviceWatcher;
	QTimer *m_pollTimer;
};
