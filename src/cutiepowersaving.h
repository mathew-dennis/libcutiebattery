#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QTimer>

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
// g_settings_new() is documented to g_error() (i.e. abort the whole
// process) in that case - so, like mps's own settings.c
// (notify_settings()), every access here goes through
// g_settings_schema_source_lookup() first instead of constructing a
// GSettings blindly. `available` reflects whether that lookup succeeded.
//
// Unlike BatteryHistory's UPower watcher, this isn't watching a D-Bus
// service come and go - a schema only appears/disappears when a package
// is (un)installed, which doesn't happen while this process is running
// in any normal case. The one real exception is active development
// (installing mobile-power-saver-droidian while cutie-settings is
// already open), so availability is still re-checked lazily on every
// poll tick rather than fixed at construction - see _ensureSettings().
//
// Reads happen on a plain QTimer poll rather than by connecting to
// GSettings' "changed" signal. That signal is delivered as a D-Bus
// signal from dconf, dispatched through GLib's main context - since
// Cutie apps run Qt's event loop, not glib's, nothing would ever pump
// that context and the handler would simply never fire. Polling
// sidesteps that entirely, and a local GSettings read is cheap enough
// (mmap'd dconf database, no D-Bus round trip) that a short interval
// costs nothing. This only exists to catch changes made by some *other*
// process - e.g. cutie-panel and cutie-settings both showing this
// toggle; anything changed through this class's own setters below is
// applied to m_settings and reflected in the properties immediately,
// without waiting on the timer.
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
	Q_PROPERTY(bool screenOffPowerSaving READ screenOffPowerSaving WRITE setScreenOffPowerSaving NOTIFY screenOffPowerSavingChanged)
	// Bluetooth-specific powersave, independent of the doze cycle above
	// - mps's user/manager.c ties this straight to screen state.
	Q_PROPERTY(bool bluetoothPowerSaving READ bluetoothPowerSaving WRITE setBluetoothPowerSaving NOTIFY bluetoothPowerSavingChanged)
	// Moves the modem to a lower data mode once idle. Defaults to off
	// upstream (org.adishatz.Mps.gschema.xml) since it can affect
	// call/SMS latency on some modems - worth surfacing that in the UI
	// copy, not just the switch.
	Q_PROPERTY(bool radioPowerSaving READ radioPowerSaving WRITE setRadioPowerSaving NOTIFY radioPowerSavingChanged)
	// Whether the org.adishatz.Mps schema is installed at all, i.e.
	// whether mobile-power-saver-droidian is present on this device.
	// QML should hide or disable the power-saving section rather than
	// show toggles that silently do nothing when this is false.
	Q_PROPERTY(bool available READ available NOTIFY availableChanged)

    public:
	explicit PowerSaving(QObject *parent = nullptr);
	~PowerSaving() override;

	bool screenOffPowerSaving() const { return m_screenOffPowerSaving; }
	bool bluetoothPowerSaving() const { return m_bluetoothPowerSaving; }
	bool radioPowerSaving() const { return m_radioPowerSaving; }
	bool available() const { return m_settings != nullptr; }

	void setScreenOffPowerSaving(bool value);
	void setBluetoothPowerSaving(bool value);
	void setRadioPowerSaving(bool value);

	// Generic access to the schema's list-of-string keys (the
	// *-blacklist / suspend-*-services keys - app exclusion lists,
	// service suspend lists). Not surfaced as Q_PROPERTYs since there's
	// no fixed set of them worth hardcoding here; use this from an
	// exclusion-list page instead. Returns {}/no-ops if `available` is
	// false. GSettings itself checks `key` against the schema's actual
	// type and logs a non-fatal g_critical() (not a crash) if it's not
	// an "as" key - check `available` and stick to real schema keys
	// rather than relying on that.
	Q_INVOKABLE QStringList stringListValue(const QString &key) const;
	Q_INVOKABLE void setStringListValue(const QString &key, const QStringList &value);

	// Re-reads every key immediately - used when the battery settings
	// page opens so it doesn't have to wait for the next poll tick.
	// Also re-checks schema availability, in case mobile-power-saver-
	// droidian was installed after this singleton was constructed.
	Q_INVOKABLE void refresh();

    Q_SIGNALS:
	void screenOffPowerSavingChanged();
	void bluetoothPowerSavingChanged();
	void radioPowerSavingChanged();
	void availableChanged();

    private Q_SLOTS:
	void _poll();

    private:
	// Constructs m_settings on first successful lookup; a no-op if
	// already constructed. Never calls g_settings_new()/
	// g_settings_new_full() without confirming the schema exists first
	// - see the class comment above on why that matters.
	bool _ensureSettings();

	GSettings *m_settings = nullptr;
	bool m_screenOffPowerSaving = false;
	bool m_bluetoothPowerSaving = false;
	bool m_radioPowerSaving = false;
	QTimer *m_pollTimer;
};
