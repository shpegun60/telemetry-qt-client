// The second press of a double click whose first one took away what it was
// aimed at: for as long as it may come, the place of the first press, as large
// as a row is high, takes it, so that it lands on nothing that has come there
// since; whoever placed it may do something with it (taken). A press beside
// goes where it is aimed. MIT.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import Telemetry.UX

Basic.Popup {
    id: second
    signal taken()
    // The place in the window: item.mapToItem(Overlay.overlay, pressX, pressY),
    // asked for before the first press does its work.
    function expect(place) {
        x = place.x - width / 2
        y = place.y - height / 2
        open()
    }
    parent: Overlay.overlay
    width: Type.rowHeight
    height: Type.rowHeight
    padding: 0
    closePolicy: Popup.NoAutoClose
    background: null
    contentItem: MouseArea {
        id: catcher
        onPressed: second.taken()
        // Until the release, which would else go to what lies beneath.
        onReleased: second.close()
        onCanceled: second.close()
    }
    Timer {
        running: second.opened && !catcher.pressed
        interval: Qt.styleHints.mouseDoubleClickInterval
        onTriggered: second.close()
    }
}
