cmake_minimum_required(VERSION 3.16)
project(cutiebattery VERSION 1.0 LANGUAGES CXX)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Qml DBus)

qt_standard_project_setup()

# ── QML plugin ────────────────────────────────────────────────────────────
# BatteryHistory registers itself via the QML_ELEMENT/QML_SINGLETON macros
# in cutiebatteryhistory.h (Qt6 automatic registration) - no manual
# plugin.cpp/registerTypes needed, same as CutieScreenLock.
#
# There is no separate core library here the way libcutiescreenlock splits
# cutiescreenlockauth out: that split exists because cutie-panel needs to
# link the real PAM authority directly. UPower is already the system-wide
# authority for battery state, so this plugin is the only artifact - just
# a D-Bus client - and there's nothing for a host process to link instead.
qt_add_qml_module(qmlcutiebatteryplugin
	URI Cutie.Battery
	VERSION 1.0
	PLUGIN_TARGET qmlcutiebatteryplugin
	OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/Cutie/Battery
	SOURCES
		src/cutiebatteryhistory.h
		src/cutiebatteryhistory.cpp
)

# The generated qmltyperegistrations.cpp does `#include <cutiebatteryhistory.h>`
# (angle brackets) - without this, that generated file can't see the class.
target_include_directories(qmlcutiebatteryplugin PRIVATE src)

target_link_libraries(qmlcutiebatteryplugin PRIVATE Qt::Core Qt::Qml Qt::DBus)

install(TARGETS qmlcutiebatteryplugin
	DESTINATION "${CMAKE_INSTALL_LIBDIR}/qt6/qml/Cutie/Battery")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/Cutie/Battery/qmldir"
	DESTINATION "${CMAKE_INSTALL_LIBDIR}/qt6/qml/Cutie/Battery")
