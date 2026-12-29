#include "cutiepowersaving.h"

#include <gio/gio.h>

#include <QLoggingCategory>

Q_LOGGING_CATEGORY(cutiePowerSaving, "cutie.battery.powersaving")

static const char *kSchemaId = "org.adishatz.Mps";
static const char *kKeyScreenOffPowerSaving = "screen-off-power-saving";
static const char *kKeyBluetoothPowerSaving = "bluetooth-power-saving";
static const char *kKeyRadioPowerSaving = "radio-power-saving";

PowerSaving::PowerSaving(QObject *parent) : QObject(parent)
{
	GSettingsSchemaSource *source = g_settings_schema_source_get_default();
	GSettingsSchema *schema = source
		? g_settings_schema_source_lookup(source, kSchemaId, TRUE)
		: nullptr;
	if (!schema) {
		qCDebug(cutiePowerSaving) << kSchemaId << "schema not installed";
		return;
	}

	m_settings = g_settings_new_full(schema, nullptr, nullptr);
	g_settings_schema_unref(schema);

	g_signal_connect(m_settings, "changed",
		G_CALLBACK(+[](GSettings *, const gchar *, gpointer self) {
			Q_EMIT static_cast<PowerSaving *>(self)->changed();
		}), this);
}

PowerSaving::~PowerSaving()
{
	if (m_settings)
		g_object_unref(m_settings);
}

bool PowerSaving::_get(const char *key) const
{
	return m_settings && g_settings_get_boolean(m_settings, key);
}

// The "changed" handler above emits the QML notification.
void PowerSaving::_set(const char *key, bool value)
{
	if (m_settings && !g_settings_set_boolean(m_settings, key, value))
		qCWarning(cutiePowerSaving) << "failed to set" << key;
}

bool PowerSaving::screenOffPowerSaving() const { return _get(kKeyScreenOffPowerSaving); }
bool PowerSaving::bluetoothPowerSaving() const { return _get(kKeyBluetoothPowerSaving); }
bool PowerSaving::radioPowerSaving() const { return _get(kKeyRadioPowerSaving); }

void PowerSaving::setScreenOffPowerSaving(bool value) { _set(kKeyScreenOffPowerSaving, value); }
void PowerSaving::setBluetoothPowerSaving(bool value) { _set(kKeyBluetoothPowerSaving, value); }
void PowerSaving::setRadioPowerSaving(bool value) { _set(kKeyRadioPowerSaving, value); }
