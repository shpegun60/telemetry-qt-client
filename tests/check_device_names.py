#!/usr/bin/env python3
"""A device is called the same everywhere: TelemetrySession.shownName in QML, deviceHere() in C++. MIT.

    python tests/check_device_names.py

And no check has the list of names of whoever runs it, nor the descriptions that a program of his has read: each script that starts a
program imports own_names first.

Finds who takes the name from the connection himself. That one is what the device says, and is right in a
few places only, each in the list below with why. Standard library only; the search itself is the library's
(telemetry-ux, tests/support/one_name.py), which holds its own sources to it too.
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'third-party/telemetry-ux/tests/support'))
from one_name import chained, outside
from own_names import unguarded

SAYS = {
    'app/Main.qml': [('connection.deviceName.length > 0 ? Format.fill(qsTr("%1 (%2)")', 'the Log says which device is called otherwise from now on')],
    'app/connection/ConnectionChip.qml': [('session.deviceName.length > 0 && session.deviceName !== deviceName', 'the tip says what it calls itself'),
                                            ('qsTr("Calls itself %1")', 'the same')],
    'app/connection/ConnectionController.qml': [('session.deviceId, session.deviceName, session.keepsName)', 'Recent keeps what the device says, beside its ID'),
                                                ('own: session.deviceName', 'the same of the one that is looked for: it is called by both, as they are then')],
    'app/connection/emulated/EmulatedDeviceWindow.qml': [('settings.device.deviceName', "the emulated device's own settings")],
    'app/device/RenameDevice.qml': [('session.deviceName', "the device's own name is what is changed here")],
    'app/program/ProgramSource.cpp': [('connection->deviceName()', 'a program is called after what the device says')],
    'app/project/ProjectProblems.qml': [('own: owner.session.deviceName', 'kept beside its ID, to ask what it is called later')],
    'app/project/DeviceModelCopy.cpp': [('connection_->deviceName()', 'kept beside its ID with the copy')],
}

if __name__ == '__main__':
    found = outside(ROOT, ['app'], SAYS)
    for line in found:
        print(line)
    if found:
        sys.exit("A device's name is taken past shownName and deviceHere()")
    if lines := chained(ROOT, ['app']):
        sys.exit('A name may have a %1 of its own, and the next .arg() goes there; Format.fill() puts all in at once:\n' + '\n'.join(lines))
    if scripts := unguarded(ROOT / 'tests', '*.py'):
        sys.exit('These start programs with the list of names and the descriptions of the person who runs them, and want `import own_names`: ' + ', '.join(scripts))
    print('device names: one place says what a device is called')
