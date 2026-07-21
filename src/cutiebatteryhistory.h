#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include <QDBusServiceWatcher>

// Battery history, read from UPower over D-Bus. Registered directly via
// QML_ELEMENT/QML_SINGLETON (Qt6 automatic registration) - no manual
// plugin.cpp/registerTypes, same as CutieScreenLock.
//
// Unlike libcutiescreenlock, there is no separate privileged core library
// here: UPower is already the system-wide authority, so this is a plain
// D-Bus client with nothing else for a host process to link directly.
// That's why this repo ships a single qml6-module-cutiebattery package
// instead of libcutiescreenlock's lib/-dev/qml6-module split.
//
// import Cutie.Battery
// BatteryHistory.points
class BatteryHistory : public QObject {
	Q_OBJECT
	QML_ELEMENT
	QML_SINGLETON

	Q_PROPERTY(QVariantList points READ points NOTIFY pointsChanged)
	// Whether UPower is reachable right now. Backed by a
	// QDBusServiceWatcher rather than a one-off check, for the same
	// reason as CutieScreenLock::available - a plain bool getter would
	// only ever be evaluated once by a QML binding and could freeze at
	// false if UPower wasn't up yet at that exact instant.
	Q_PROPERTY(bool available READ available NOTIFY availableChanged)

    public:
	explicit BatteryHistory(QObject *parent = nullptr);

	QVariantList points() const { return m_points; }
	bool available() const;

	Q_INVOKABLE void refresh();

    Q_SIGNALS:
	void pointsChanged();
	void availableChanged();

    private Q_SLOTS:
	void _onServiceRegistered();
	void _onServiceUnregistered();

    private:
	QVariantList m_points;
	QDBusServiceWatcher *m_serviceWatcher;
};
