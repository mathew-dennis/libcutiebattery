# libcutiebattery

`Cutie.Battery` QML module for cutie-settings/cutie-sysmonitor.

```qml
import Cutie.Battery
```

## `BatteryHistory` (singleton)

D-Bus client for UPower's battery state and charge history. See
`src/cutiebatteryhistory.h` for the full property list
(`percentage`, `stateString`, `timeRemaining`, `energyRate`, `energy`,
`voltage`, `capacity`, `energyFull`, `energyFullDesign`, `technology`,
`voltageMinDesign`, `chargeStartThreshold`, `chargeEndThreshold`, `points`,
`levels`). Unavailable numbers are 0. `points` and `levels` are sorted oldest
first and trimmed to the current charge cycle within the last 48h.

## `PowerSaving` (singleton)

GSettings client for [mobile-power-saver-droidian](https://github.com/adishatz/mobile-power-saver)'s
`org.adishatz.Mps` schema - the screen-off/bluetooth/radio power-saving
toggles shown on the battery settings page. `available` is `false` if
mobile-power-saver-droidian isn't installed; check it before relying on
the toggles doing anything.

```qml
Switch {
    enabled: PowerSaving.available
    checked: PowerSaving.screenOffPowerSaving
    onToggled: PowerSaving.screenOffPowerSaving = checked
}
```

Also exposes `bluetoothPowerSaving` and `radioPowerSaving`.
