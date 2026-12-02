import QtQuick
import QtQuick.Controls

// A slim scroll bar that only shows itself while it's useful.
ScrollBar {
    id: bar
    width: 8
    policy: ScrollBar.AsNeeded
    contentItem: Rectangle {
        implicitWidth: 4
        radius: 2
        color: bar.pressed ? theme.dim : theme.faint
        opacity: bar.active ? 0.9 : 0
        Behavior on opacity { NumberAnimation { duration: 250 } }
    }
    background: Item {}
}
