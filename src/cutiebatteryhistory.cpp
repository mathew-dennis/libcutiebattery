#include "cutiebatteryhistory.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(cutieBattery, "cutie.battery")

static const char *kService = "org.freedesktop.UPower";
static const char *kPath = "/org/freedesktop/UPower";
static const char *kInterface = "org.freedesktop.UPower";
static const char *kDeviceInterface = "org.freedesktop.UPower.Device";

BatteryHistory::BatteryHistory(QObject *parent) : QObject(parent)
{
	QDBusConnection bus = QDBusConnection::systemBus();

	// UPower and cutie-sysmonitor/cutie-settings start independently -
	// whichever starts first must not get stuck assuming the other is
	// permanently absent, so this watches the actual bus instead of
	// checking once at construction time.
	m_serviceWatcher = new QDBusServiceWatcher(
		QString::fromLatin1(kService), bus,
		QDBusServiceWatcher::WatchForRegistration |
			QDBusServiceWatcher::WatchForUnregistration,
		this);
	connect(m_serviceWatcher, &QDBusServiceWatcher::serviceRegistered, this,
		&BatteryHistory::_onServiceRegistered);
	connect(m_serviceWatcher, &QDBusServiceWatcher::serviceUnregistered,
		this, &BatteryHistory::_onServiceUnregistered);

	// Percentage/state change on their own even if nobody calls
	// refresh() - poll them so a page just sitting open stays live.
	// GetHistory is left to explicit refresh() calls since it's a
	// heavier query and its data doesn't change on a 30s cadence.
	m_pollTimer = new QTimer(this);
	m_pollTimer->setInterval(30000);
	connect(m_pollTimer, &QTimer::timeout, this, &BatteryHistory::refresh);
	m_pollTimer->start();

	qCDebug(cutieBattery) << "started, UPower available at construction:" << available();

	refresh();
}

bool BatteryHistory::available() const
{
	return QDBusConnection::systemBus().interface()->isServiceRegistered(
		QString::fromLatin1(kService));
}

void BatteryHistory::_onServiceRegistered()
{
	qCDebug(cutieBattery) << "UPower appeared on the bus";
	Q_EMIT availableChanged();
	refresh();
}

void BatteryHistory::_onServiceUnregistered()
{
	qCDebug(cutieBattery) << "UPower disappeared from the bus";
	Q_EMIT availableChanged();
}

static QString stateToString(uint state)
{
	switch (state) {
	case 1: return QStringLiteral("Charging");
	case 2: return QStringLiteral("Discharging");
	case 3: return QStringLiteral("Empty");
	case 4: return QStringLiteral("Fully charged");
	case 5: return QStringLiteral("Pending charge");
	case 6: return QStringLiteral("Pending discharge");
	default: return QStringLiteral("Unknown");
	}
}

static QString findBatteryDevicePath()
{
	QDBusInterface upower(QString::fromLatin1(kService), QString::fromLatin1(kPath),
		QString::fromLatin1(kInterface), QDBusConnection::systemBus());
	QDBusReply<QList<QDBusObjectPath>> devices = upower.call("EnumerateDevices");
	if (!devices.isValid()) {
		qCWarning(cutieBattery) << "EnumerateDevices failed:" << devices.error().message();
		return QString();
	}

	for (const QDBusObjectPath &path : devices.value()) {
		QDBusInterface deviceIface(QString::fromLatin1(kService), path.path(),
			QString::fromLatin1(kDeviceInterface), QDBusConnection::systemBus());
		// UPower.Device.Type: 2 == Battery. DisplayDevice (Type 0,
		// "Unknown") is excluded on purpose - it doesn't support
		// GetHistory, only the real battery device does.
		if (deviceIface.property("Type").toUInt() == 2) {
			qCDebug(cutieBattery) << "battery device for history:" << path.path();
			return path.path();
		}
	}

	qCWarning(cutieBattery) << "no battery-type device found among" << devices.value().size() << "device(s)";
	return QString();
}

void BatteryHistory::refresh()
{
	QDBusInterface upower(QString::fromLatin1(kService), QString::fromLatin1(kPath),
		QString::fromLatin1(kInterface), QDBusConnection::systemBus());
	QDBusReply<QDBusObjectPath> device = upower.call("GetDisplayDevice");
	if (!device.isValid()) {
		qCWarning(cutieBattery) << "GetDisplayDevice failed:" << device.error().message();
		return;
	}
	qCDebug(cutieBattery) << "display device:" << device.value().path();

	QDBusInterface displayIface(QString::fromLatin1(kService), device.value().path(),
		QString::fromLatin1(kDeviceInterface), QDBusConnection::systemBus());

	// Live properties come from DisplayDevice - it's the aggregate UPower
	// itself recommends showing, and it does support these.
	QVariant percentageProp = displayIface.property("Percentage");
	QVariant stateProp = displayIface.property("State");
	qCDebug(cutieBattery) << "Percentage property valid:" << percentageProp.isValid()
			      << "value:" << percentageProp
			      << "| State property valid:" << stateProp.isValid()
			      << "value:" << stateProp;

	m_percentage = percentageProp.toDouble();
	m_stateString = stateToString(stateProp.toUInt());
	m_timeToEmpty = displayIface.property("TimeToEmpty").toLongLong();
	m_timeToFull = displayIface.property("TimeToFull").toLongLong();
	Q_EMIT stateChanged();

	// History does NOT work on DisplayDevice ("device does not support
	// getting history") - it has to be requested from the real battery
	// device found via EnumerateDevices.
	QString batteryPath = findBatteryDevicePath();
	if (batteryPath.isEmpty())
		return;

	QDBusInterface batteryIface(QString::fromLatin1(kService), batteryPath,
		QString::fromLatin1(kDeviceInterface), QDBusConnection::systemBus());

	// EnergyRate/Capacity are also DisplayDevice-unsupported in
	// practice on some UPower builds, so read them from the real
	// device alongside history.
	m_energyRate = batteryIface.property("EnergyRate").toDouble();
	m_capacity = batteryIface.property("Capacity").toDouble();
	Q_EMIT stateChanged();

	// type "charge" -> percentage points over the last 24h, full resolution.
	// May legitimately come back empty if UPower hasn't accumulated
	// history yet - callers must not assume this is populated.
	QDBusReply<QDBusArgument> reply = batteryIface.call("GetHistory", "charge", (uint)86400, (uint)0);
	if (!reply.isValid()) {
		qCWarning(cutieBattery) << "GetHistory failed:" << reply.error().message();
		return;
	}

	QVariantList points;
	const QDBusArgument &arg = reply.value();
	arg.beginArray();
	while (!arg.atEnd()) {
		uint time, state;
		double value;
		arg.beginStructure();
		arg >> time >> value >> state;
		arg.endStructure();
		points.append(QVariantMap{ { "time", time }, { "value", value } });
	}
	arg.endArray();

	qCDebug(cutieBattery) << "GetHistory returned" << points.size() << "point(s)";

	m_points = points;
	Q_EMIT pointsChanged();
}
