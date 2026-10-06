#include "cutiebatteryhistory.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDateTime>
#include <QLoggingCategory>
#include <QVariant>
#include <limits>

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

	// Live stats are cheap (a handful of D-Bus property reads), so poll
	// them often enough to feel live.
	m_liveTimer = new QTimer(this);
	m_liveTimer->setInterval(5000);
	connect(m_liveTimer, &QTimer::timeout, this, &BatteryHistory::_refreshLive);
	m_liveTimer->start();

	// History is heavier (EnumerateDevices + GetHistory) and doesn't
	// change meaningfully every few seconds, so it gets its own slower
	// timer instead of riding along on the live one.
	m_historyTimer = new QTimer(this);
	m_historyTimer->setInterval(60000);
	connect(m_historyTimer, &QTimer::timeout, this, &BatteryHistory::_refreshHistory);
	m_historyTimer->start();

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
	m_cachedBatteryPath.clear(); // re-resolve, paths may differ after a restart
	Q_EMIT availableChanged();
	refresh();
}

void BatteryHistory::_onServiceUnregistered()
{
	qCDebug(cutieBattery) << "UPower disappeared from the bus";
	m_cachedBatteryPath.clear();
	Q_EMIT availableChanged();
}

void BatteryHistory::refresh()
{
	_refreshLive();
	_refreshHistory();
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

static QString technologyToString(uint technology)
{
	switch (technology) {
	case 1: return QStringLiteral("Lithium ion");
	case 2: return QStringLiteral("Lithium polymer");
	case 3: return QStringLiteral("Lithium iron phosphate");
	case 4: return QStringLiteral("Lead acid");
	case 5: return QStringLiteral("Nickel cadmium");
	case 6: return QStringLiteral("Nickel metal hydride");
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
			qCDebug(cutieBattery) << "battery device:" << path.path();
			return path.path();
		}
	}

	qCWarning(cutieBattery) << "no battery-type device found among" << devices.value().size() << "device(s)";
	return QString();
}

QString BatteryHistory::_batteryDevicePath()
{
	if (m_cachedBatteryPath.isEmpty())
		m_cachedBatteryPath = findBatteryDevicePath();
	return m_cachedBatteryPath;
}

// Keeps `points` meaningful as "the current battery story", not just raw
// GetHistory output:
//  - enforces a 24h floor. GetHistory is already called with a 24h
//    timespan, but that argument isn't reliably honored by every UPower
//    backend, so this is a defensive re-check rather than trusting it
//    blindly.
//  - if the battery was at (near) 100% at some point in the window,
//    drops everything before that. Older than the last full charge is a
//    previous cycle, not "how did I get to where I am now" - unless
//    that full charge is itself older than the 24h floor, in which case
//    the 24h floor still wins (a full charge from days ago shouldn't
//    pull in days of history).
static QVariantList filterHistoryPoints(const QVariantList &points)
{
	qint64 dayAgo = QDateTime::currentSecsSinceEpoch() - 86400;
	qint64 cutoff = dayAgo;

	qint64 lastFullChargeTime = 0;
	for (const QVariant &point : points) {
		QVariantMap map = point.toMap();
		if (map.value("value").toDouble() >= 99.5)
			lastFullChargeTime = qMax(lastFullChargeTime, map.value("time").toLongLong());
	}
	if (lastFullChargeTime > 0)
		cutoff = qMax(cutoff, lastFullChargeTime);

	QVariantList filtered;
	for (const QVariant &point : points) {
		if (point.toMap().value("time").toLongLong() >= cutoff)
			filtered.append(point);
	}
	return filtered;
}

void BatteryHistory::_refreshLive()
{
	QDBusInterface upower(QString::fromLatin1(kService), QString::fromLatin1(kPath),
		QString::fromLatin1(kInterface), QDBusConnection::systemBus());
	QDBusReply<QDBusObjectPath> device = upower.call("GetDisplayDevice");
	if (!device.isValid()) {
		qCWarning(cutieBattery) << "GetDisplayDevice failed:" << device.error().message();
		return;
	}

	QDBusInterface displayIface(QString::fromLatin1(kService), device.value().path(),
		QString::fromLatin1(kDeviceInterface), QDBusConnection::systemBus());

	// Percentage/State/TimeToEmpty/TimeToFull come from DisplayDevice -
	// it's the aggregate UPower recommends showing.
	m_percentage = displayIface.property("Percentage").toDouble();
	m_stateString = stateToString(displayIface.property("State").toUInt());
	m_timeToEmpty = displayIface.property("TimeToEmpty").toLongLong();
	m_timeToFull = displayIface.property("TimeToFull").toLongLong();

	// Energy, rate, voltage, health, and hardware details come from the
	// real battery device; the aggregate display device doesn't reliably
	// expose them. Individual values may be unset on some device drivers.
	QString batteryPath = _batteryDevicePath();
	if (!batteryPath.isEmpty()) {
		QDBusInterface batteryIface(QString::fromLatin1(kService), batteryPath,
			QString::fromLatin1(kDeviceInterface), QDBusConnection::systemBus());
		m_energyRate = batteryIface.property("EnergyRate").toDouble();
		m_energy = batteryIface.property("Energy").toDouble();
		m_voltage = batteryIface.property("Voltage").toDouble();
		m_capacity = batteryIface.property("Capacity").toDouble();
		m_energyFull = batteryIface.property("EnergyFull").toDouble();
		m_energyFullDesign = batteryIface.property("EnergyFullDesign").toDouble();
		m_technology = technologyToString(batteryIface.property("Technology").toUInt());
		m_voltageMinDesign = batteryIface.property("VoltageMinDesign").toDouble();
		const uint unavailable = std::numeric_limits<uint>::max();
		const QVariant startThreshold = batteryIface.property("ChargeStartThreshold");
		const QVariant endThreshold = batteryIface.property("ChargeEndThreshold");
		m_chargeStartThreshold = startThreshold.toUInt();
		m_chargeEndThreshold = endThreshold.toUInt();
		m_hasChargeStartThreshold = startThreshold.isValid() && m_chargeStartThreshold != unavailable;
		m_hasChargeEndThreshold = endThreshold.isValid() && m_chargeEndThreshold != unavailable;
		if (!m_hasChargeStartThreshold)
			m_chargeStartThreshold = 0;
		if (!m_hasChargeEndThreshold)
			m_chargeEndThreshold = 0;
	} else {
		m_energyRate = 0.0;
		m_energy = 0.0;
		m_voltage = 0.0;
		m_capacity = 0.0;
		m_energyFull = 0.0;
		m_energyFullDesign = 0.0;
		m_technology = QStringLiteral("Unknown");
		m_voltageMinDesign = 0.0;
		m_chargeStartThreshold = 0;
		m_chargeEndThreshold = 0;
		m_hasChargeStartThreshold = false;
		m_hasChargeEndThreshold = false;
	}

	qCDebug(cutieBattery) << "percentage:" << m_percentage << "state:" << m_stateString
			      << "timeToEmpty:" << m_timeToEmpty << "timeToFull:" << m_timeToFull
			      << "energyRate:" << m_energyRate << "capacity:" << m_capacity;

	Q_EMIT stateChanged();
}

void BatteryHistory::_refreshHistory()
{
	QString batteryPath = _batteryDevicePath();
	if (batteryPath.isEmpty())
		return;

	QDBusInterface batteryIface(QString::fromLatin1(kService), batteryPath,
		QString::fromLatin1(kDeviceInterface), QDBusConnection::systemBus());
	// type "charge" -> percentage points over the last 24h, full resolution.
	// May legitimately come back empty if UPower hasn't accumulated
	// history yet - callers must not assume this is populated.
	QDBusReply<QDBusArgument> reply = batteryIface.call("GetHistory", "charge", (uint)86400, (uint)0);
	if (!reply.isValid()) {
		qCWarning(cutieBattery) << "GetHistory failed:" << reply.error().message();
		// Path may have gone stale (device replaced/renumbered) - drop
		// the cache so the next attempt re-resolves instead of
		// repeating the same failing call forever.
		m_cachedBatteryPath.clear();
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

	qCDebug(cutieBattery) << "GetHistory returned" << points.size() << "point(s) before filtering";

	points = filterHistoryPoints(points);

	qCDebug(cutieBattery) << points.size() << "point(s) after 24h/last-full-charge filtering";

	m_points = points;
	Q_EMIT pointsChanged();
}
