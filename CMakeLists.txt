cmake_minimum_required(VERSION 3.16)
project(cutiebattery VERSION 1.0 LANGUAGES CXX)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Qml DBus)

# PowerSaving (below) talks to GSettings directly via GIO rather than
# through a Qt binding - see cutiepowersaving.h for why. gio-2.0's
# pkg-config Requires already pulls in glib-2.0/gobject-2.0's cflags/libs,
# so this is the only pkg-config lookup needed.
find_package(PkgConfig REQUIRED)
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)

qt_standard_project_setup()

# ── QML plugin ────────────────────────────────────────────────────────────
# BatteryHistory and PowerSaving both register themselves via the
# QML_ELEMENT/QML_SINGLETON macros in their headers (Qt6 automatic
# registration) - no manual plugin.cpp/registerTypes needed, same as
# CutieScreenLock.
#
# There is no separate core library here the way libcutiescreenlock splits
# cutiescreenlockauth out: that split exists because cutie-panel needs to
# link the real PAM authority directly. UPower and dconf (via GSettings)
# are already the system-wide authorities for battery state and mps
# config respectively, so this plugin is the only artifact - just a
# D-Bus/GSettings client - and there's nothing for a host process to link
# instead.
qt_add_qml_module(qmlcutiebatteryplugin
	URI Cutie.Battery
	VERSION 1.0
	PLUGIN_TARGET qmlcutiebatteryplugin
	OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/Cutie/Battery
	SOURCES
		src/cutiebatteryhistory.h
		src/cutiebatteryhistory.cpp
		src/cutiepowersaving.h
		src/cutiepowersaving.cpp
)

# The generated qmltyperegistrations.cpp does `#include <cutiebatteryhistory.h>`
# (angle brackets) - without this, that generated file can't see the class.
target_include_directories(qmlcutiebatteryplugin PRIVATE src)

target_link_libraries(qmlcutiebatteryplugin PRIVATE Qt::Core Qt::Qml Qt::DBus PkgConfig::GIO)

# gio/gdbusintrospection.h (pulled in by cutiepowersaving.cpp) declares a
# struct field literally named `signals` - Qt's bare `signals`/`slots`/
# `emit` macros silently mangle that the moment both headers land in one
# translation unit, however carefully the #includes are ordered. Every
# file in this plugin already spells out Q_SIGNALS/Q_SLOTS/Q_EMIT instead
# of the bare keywords, so this is a no-op for existing code and just
# closes off the collision for good.
target_compile_definitions(qmlcutiebatteryplugin PRIVATE QT_NO_KEYWORDS)

install(TARGETS qmlcutiebatteryplugin
	DESTINATION "${CMAKE_INSTALL_LIBDIR}/qt6/qml/Cutie/Battery")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/Cutie/Battery/qmldir"
	DESTINATION "${CMAKE_INSTALL_LIBDIR}/qt6/qml/Cutie/Battery")
