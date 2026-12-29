#include "cutiebatteryhistory.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDateTime>
#include <QLoggingCategory>
#include <QVariant>
#include <algorithm>
#include <limits>

Q_LOGGING_CATEGORY(cutieBattery, "cutie.battery")

static const char *kService = "org.freedesktop.UPower";
static const char *kPath = "/org/freedesktop/UPower";
static const char *kInterface = "org.freedesktop.UPower";
static const char *kDeviceInterface = "org.freedesktop.UPower.Device";
static const char *kDisplayDevicePath = "/org/freedesktop/UPower/devices/DisplayDevice";

BatteryHistory::BatteryHistory(QObject *parent) : QObject(parent)
{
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

	refresh();
}

QList<double> BatteryHistory::levels() const
{
	QList<double> levels;
	for (const QVariant &point : m_points)
		levels.append(point.toMap().value("value").toDouble() / 100.0);
	return levels;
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

static const uint kHistoryWindowSecs = 2 * 86400;

static double pointValue(const QVariant &point)
{
	return point.toMap().value("value").toDouble();
}

static qlonglong pointTime(const QVariant &point)
{
	return point.toMap().value("time").toLongLong();
}

// Drops everything before the last time the battery started draining from
// full, so the graph shows the current cycle. Expects oldest-first points.
static void trimToLastFullCharge(QVariantList &points)
{
	for (int i = points.size() - 2; i >= 0; --i) {
		if (pointValue(points[i]) >= 99.5 && pointValue(points[i + 1]) < 99.5) {
			points.remove(0, i);
			return;
		}
	}
}

void BatteryHistory::_refreshLive()
{
	QDBusInterface display(kService, kDisplayDevicePath, kDeviceInterface,
		QDBusConnection::systemBus());
	// If there is no battery device, these properties read as 0.
	QDBusInterface battery(kService, _batteryDevicePath(), kDeviceInterface,
		QDBusConnection::systemBus());

	const uint state = display.property("State").toUInt();
	m_percentage = display.property("Percentage").toDouble();
	m_stateString = stateToString(state);

	m_energyRate = battery.property("EnergyRate").toDouble();
	m_energy = battery.property("Energy").toDouble();
	m_voltage = battery.property("Voltage").toDouble();
	m_capacity = battery.property("Capacity").toDouble();
	m_energyFull = battery.property("EnergyFull").toDouble();
	m_energyFullDesign = battery.property("EnergyFullDesign").toDouble();
	m_technology = technologyToString(battery.property("Technology").toUInt());
	m_voltageMinDesign = battery.property("VoltageMinDesign").toDouble();

	auto threshold = [&battery](const char *name) {
		const uint value = battery.property(name).toUInt();
		return value == std::numeric_limits<uint>::max() ? 0u : value;
	};
	m_chargeStartThreshold = threshold("ChargeStartThreshold");
	m_chargeEndThreshold = threshold("ChargeEndThreshold");

	// UPower's estimate is meaningless when the rate is close to zero.
	m_timeRemaining = qAbs(m_energyRate) < 0.05 ? 0
		: display.property(state == 1 ? "TimeToFull" : "TimeToEmpty").toLongLong();

	qCDebug(cutieBattery) << "percentage:" << m_percentage << "state:" << m_stateString
			      << "timeRemaining:" << m_timeRemaining << "energyRate:" << m_energyRate;

	Q_EMIT stateChanged();
}

void BatteryHistory::_refreshHistory()
{
	QString batteryPath = _batteryDevicePath();
	if (batteryPath.isEmpty())
		return;

	QDBusInterface batteryIface(QString::fromLatin1(kService), batteryPath,
		QString::fromLatin1(kDeviceInterface), QDBusConnection::systemBus());
	// type "charge" -> percentage points over the last 48h, full resolution.
	// May legitimately come back empty if UPower hasn't accumulated
	// history yet - callers must not assume this is populated.
	QDBusReply<QDBusArgument> reply = batteryIface.call(
		"GetHistory", "charge", kHistoryWindowSecs, (uint)0);
	if (!reply.isValid()) {
		qCWarning(cutieBattery) << "GetHistory failed:" << reply.error().message();
		// Path may have gone stale (device replaced/renumbered) - drop
		// the cache so the next attempt re-resolves instead of
		// repeating the same failing call forever.
		m_cachedBatteryPath.clear();
		return;
	}

	const qint64 cutoff = QDateTime::currentSecsSinceEpoch() - kHistoryWindowSecs;
	QVariantList points;
	const QDBusArgument &arg = reply.value();
	arg.beginArray();
	while (!arg.atEnd()) {
		uint time, state;
		double value;
		arg.beginStructure();
		arg >> time >> value >> state;
		arg.endStructure();
		// State 0 (unknown) is the 0% marker UPower writes when it
		// starts, not a real reading.
		if (state != 0 && time >= cutoff)
			points.append(QVariantMap{ { "time", time }, { "value", value } });
	}
	arg.endArray();

	// GetHistory returns newest first.
	std::sort(points.begin(), points.end(), [](const QVariant &a, const QVariant &b) {
		return pointTime(a) < pointTime(b);
	});
	trimToLastFullCharge(points);

	qCDebug(cutieBattery) << "history points:" << points.size();

	m_points = points;
	Q_EMIT pointsChanged();
}
