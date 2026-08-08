#include "cutiepowersaving.h"

#include <gio/gio.h>

#include <QLoggingCategory>
#include <QVector>

Q_LOGGING_CATEGORY(cutiePowerSaving, "cutie.battery.powersaving")

static const char *kSchemaId = "org.adishatz.Mps";
static const char *kKeyScreenOffPowerSaving = "screen-off-power-saving";
static const char *kKeyBluetoothPowerSaving = "bluetooth-power-saving";
static const char *kKeyRadioPowerSaving = "radio-power-saving";

// A GSettings read is an mmap'd dconf database, not a D-Bus round trip -
// cheap enough that polling this often to catch changes from other
// processes (see class comment) isn't worth trading against responsiveness.
static const int kPollIntervalMs = 2000;

PowerSaving::PowerSaving(QObject *parent) : QObject(parent)
{
	m_pollTimer = new QTimer(this);
	m_pollTimer->setInterval(kPollIntervalMs);
	connect(m_pollTimer, &QTimer::timeout, this, &PowerSaving::_poll);
	m_pollTimer->start();

	_ensureSettings();
	qCDebug(cutiePowerSaving) << "started," << kSchemaId << "schema available:" << available();

	refresh();
}

PowerSaving::~PowerSaving()
{
	if (m_settings)
		g_object_unref(m_settings);
}

bool PowerSaving::_ensureSettings()
{
	if (m_settings)
		return true;

	GSettingsSchemaSource *source = g_settings_schema_source_get_default();
	if (!source)
		return false;

	GSettingsSchema *schema = g_settings_schema_source_lookup(source, kSchemaId, TRUE);
	if (!schema) {
		qCDebug(cutiePowerSaving) << kSchemaId << "schema not found - mobile-power-saver-droidian not installed?";
		return false;
	}

	m_settings = g_settings_new_full(schema, nullptr, nullptr);
	g_settings_schema_unref(schema);

	return m_settings != nullptr;
}

void PowerSaving::refresh()
{
	_poll();
}

void PowerSaving::_poll()
{
	bool wasAvailable = available();

	if (!_ensureSettings())
		return;

	m_screenOffPowerSaving = g_settings_get_boolean(m_settings, kKeyScreenOffPowerSaving);
	m_bluetoothPowerSaving = g_settings_get_boolean(m_settings, kKeyBluetoothPowerSaving);
	m_radioPowerSaving = g_settings_get_boolean(m_settings, kKeyRadioPowerSaving);

	Q_EMIT screenOffPowerSavingChanged();
	Q_EMIT bluetoothPowerSavingChanged();
	Q_EMIT radioPowerSavingChanged();

	qCDebug(cutiePowerSaving) << "screenOffPowerSaving:" << m_screenOffPowerSaving
				  << "bluetoothPowerSaving:" << m_bluetoothPowerSaving
				  << "radioPowerSaving:" << m_radioPowerSaving;

	if (!wasAvailable)
		Q_EMIT availableChanged();
}

void PowerSaving::setScreenOffPowerSaving(bool value)
{
	if (value == m_screenOffPowerSaving)
		return;
	if (!_ensureSettings()) {
		qCWarning(cutiePowerSaving) << "cannot set screen-off-power-saving," << kSchemaId << "schema not installed";
		return;
	}
	if (!g_settings_set_boolean(m_settings, kKeyScreenOffPowerSaving, value)) {
		qCWarning(cutiePowerSaving) << "g_settings_set_boolean failed for screen-off-power-saving";
		return;
	}
	m_screenOffPowerSaving = value;
	Q_EMIT screenOffPowerSavingChanged();
}

void PowerSaving::setBluetoothPowerSaving(bool value)
{
	if (value == m_bluetoothPowerSaving)
		return;
	if (!_ensureSettings()) {
		qCWarning(cutiePowerSaving) << "cannot set bluetooth-power-saving," << kSchemaId << "schema not installed";
		return;
	}
	if (!g_settings_set_boolean(m_settings, kKeyBluetoothPowerSaving, value)) {
		qCWarning(cutiePowerSaving) << "g_settings_set_boolean failed for bluetooth-power-saving";
		return;
	}
	m_bluetoothPowerSaving = value;
	Q_EMIT bluetoothPowerSavingChanged();
}

void PowerSaving::setRadioPowerSaving(bool value)
{
	if (value == m_radioPowerSaving)
		return;
	if (!_ensureSettings()) {
		qCWarning(cutiePowerSaving) << "cannot set radio-power-saving," << kSchemaId << "schema not installed";
		return;
	}
	if (!g_settings_set_boolean(m_settings, kKeyRadioPowerSaving, value)) {
		qCWarning(cutiePowerSaving) << "g_settings_set_boolean failed for radio-power-saving";
		return;
	}
	m_radioPowerSaving = value;
	Q_EMIT radioPowerSavingChanged();
}

QStringList PowerSaving::stringListValue(const QString &key) const
{
	if (!m_settings)
		return {};

	gchar **strv = g_settings_get_strv(m_settings, key.toUtf8().constData());
	if (!strv)
		return {};

	QStringList result;
	for (gchar **it = strv; *it; ++it)
		result << QString::fromUtf8(*it);

	g_strfreev(strv);
	return result;
}

void PowerSaving::setStringListValue(const QString &key, const QStringList &value)
{
	if (!_ensureSettings()) {
		qCWarning(cutiePowerSaving) << "cannot set" << key << "," << kSchemaId << "schema not installed";
		return;
	}

	// g_settings_set_strv() wants a NULL-terminated gchar** - build it
	// from UTF-8-owning QByteArrays first so the const gchar* array
	// below points at storage that outlives the call.
	QVector<QByteArray> utf8Values;
	utf8Values.reserve(value.size());
	for (const QString &s : value)
		utf8Values << s.toUtf8();

	QVector<const gchar *> cValues;
	cValues.reserve(utf8Values.size() + 1);
	for (const QByteArray &b : utf8Values)
		cValues << b.constData();
	cValues << nullptr;

	if (!g_settings_set_strv(m_settings, key.toUtf8().constData(), cValues.constData()))
		qCWarning(cutiePowerSaving) << "g_settings_set_strv failed for" << key;
}
