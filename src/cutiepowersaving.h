#pragma once

#include <QObject>
#include <QQmlEngine>

// Opaque GLib type, kept out of this header the way the rest of gio/glib
// is - so nothing that includes this (and gets moc-processed) has to deal
// with glib.h macros alongside Qt's. Matches GLib's own typedef, see
// G_DECLARE_FINAL_TYPE(GSettings, g_settings, G, SETTINGS, GObject) in
// <gio/gsettings.h>. Only cutiepowersaving.cpp includes <gio/gio.h>.
typedef struct _GSettings GSettings;

// Toggle access to mobile-power-saver-droidian's (org.adishatz.Mps)
// dconf-backed GSettings schema, for cutie-settings' battery page.
// Registered directly via QML_ELEMENT/QML_SINGLETON (Qt6 automatic
// registration), same as BatteryHistory - see CMakeLists.txt comment.
//
// mobile-power-saver-droidian is the daemon pair that actually *does* the
// power saving - freezing apps/services, throttling CPU/GPU, radio
// powersave - once the screen is off. It reads this same schema and
// reacts to changes itself (its user/settings.c connects to GSettings'
// "changed" signal and re-applies immediately), so this class only ever
// reads/writes GSettings; it never talks to the mps daemon directly, over
// D-Bus or otherwise - dconf is the only thing connecting the two.
//
// GSettings schemas are resolved by id against whatever's compiled into
// /usr/share/glib-2.0/schemas (glib-compile-schemas, run by
// mobile-power-saver-droidian's own install). If that package isn't
// installed, "org.adishatz.Mps" isn't a known schema id, and
// g_settings_new() would abort the process, so the schema is looked up
// first. `available` reflects whether that lookup succeeded.
//
// Values are read straight from GSettings, and its "changed" signal picks
// up changes made by other processes. That signal needs Qt to be running
// on the GLib event loop, which is the Linux default.
//
// import Cutie.Battery
// PowerSaving.screenOffPowerSaving
class PowerSaving : public QObject {
	Q_OBJECT
	QML_ELEMENT
	QML_SINGLETON

	// Master switch: once the screen's been off for a while, freeze
	// apps/services and drop CPU/GPU into powersave. See mps's
	// user/dozing.c for the actual escalation cycle this gates.
	Q_PROPERTY(bool screenOffPowerSaving READ screenOffPowerSaving WRITE setScreenOffPowerSaving NOTIFY changed)
	// Bluetooth-specific powersave, independent of the doze cycle above
	// - mps's user/manager.c ties this straight to screen state.
	Q_PROPERTY(bool bluetoothPowerSaving READ bluetoothPowerSaving WRITE setBluetoothPowerSaving NOTIFY changed)
	// Moves the modem to a lower data mode once idle. Defaults to off
	// upstream (org.adishatz.Mps.gschema.xml) since it can affect
	// call/SMS latency on some modems - worth surfacing that in the UI
	// copy, not just the switch.
	Q_PROPERTY(bool radioPowerSaving READ radioPowerSaving WRITE setRadioPowerSaving NOTIFY changed)
	// Whether mobile-power-saver-droidian's schema is installed. Checked
	// once at startup; QML should hide the section when false.
	Q_PROPERTY(bool available READ available CONSTANT)

    public:
	explicit PowerSaving(QObject *parent = nullptr);
	~PowerSaving() override;

	bool screenOffPowerSaving() const;
	bool bluetoothPowerSaving() const;
	bool radioPowerSaving() const;
	bool available() const { return m_settings != nullptr; }

	void setScreenOffPowerSaving(bool value);
	void setBluetoothPowerSaving(bool value);
	void setRadioPowerSaving(bool value);

    Q_SIGNALS:
	void changed();

    private:
	bool _get(const char *key) const;
	void _set(const char *key, bool value);

	GSettings *m_settings = nullptr;
};
