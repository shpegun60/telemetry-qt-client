#!/usr/bin/env python3
"""A device is called the same everywhere: TelemetrySession.shownName in QML, deviceHere() in C++. MIT.

    python tests/check_device_names.py

Finds who takes the name from the connection himself. That one is what the device says, and is right in a
few places only, each in the list below with why. Standard library only; the search itself is the library's
(telemetry-ux, tests/support/one_name.py), which holds its own sources to it too.
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'third-party/telemetry-ux/tests/support'))
from one_name import outside

SAYS = {
    'app/connection/ConnectionController.qml': [('session.deviceId, session.deviceName)', 'Recent keeps what the device says, beside its ID')],
    'app/connection/emulated/EmulatedDeviceWindow.qml': [('settings.device.deviceName', "the emulated device's own settings")],
    'app/device/RenameDevice.qml': [('session.deviceName', "the device's own name is what is changed here")],
    'app/program/ProgramSource.cpp': [('connection->deviceName()', 'a program is called after what the device says')],
    'app/project/DeviceModelCopy.cpp': [('connection_->deviceName()', 'kept beside its ID with the copy')],
}

if __name__ == '__main__':
    found = outside(ROOT, ['app'], SAYS)
    for line in found:
        print(line)
    if found:
        sys.exit("A device's name is taken past shownName and deviceHere()")
    print('device names: one place says what a device is called')
