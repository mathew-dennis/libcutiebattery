#include "cutiebatteryhistory.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusReply>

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

	refresh();
}

bool BatteryHistory::available() const
{
	return QDBusConnection::systemBus().interface()->isServiceRegistered(
		QString::fromLatin1(kService));
}

void BatteryHistory::_onServiceRegistered()
{
	Q_EMIT availableChanged();
	refresh();
}

void BatteryHistory::_onServiceUnregistered()
{
	Q_EMIT availableChanged();
}

void BatteryHistory::refresh()
{
	QDBusInterface upower(QString::fromLatin1(kService), QString::fromLatin1(kPath),
		QString::fromLatin1(kInterface), QDBusConnection::systemBus());
	QDBusReply<QDBusObjectPath> device = upower.call("GetDisplayDevice");
	if (!device.isValid())
		return;

	QDBusInterface deviceIface(QString::fromLatin1(kService), device.value().path(),
		QString::fromLatin1(kDeviceInterface), QDBusConnection::systemBus());
	// type "charge" -> percentage points over the last 24h, full resolution.
	QDBusReply<QDBusArgument> reply = deviceIface.call("GetHistory", "charge", (uint)86400, (uint)0);
	if (!reply.isValid())
		return;

	QVariantList points;
	QDBusArgument arg = reply.value();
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

	m_points = points;
	Q_EMIT pointsChanged();
}