import QtQuick

// A short note at the bottom of the window that slides up, waits, and goes.
Item {
    id: toast

    function show(message) {
        text.text = message
        hide.restart()
        shown = true
    }
    property bool shown: false

    width: plate.width
    height: plate.height
    opacity: shown ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: 200 } }
    transform: Translate { y: toast.shown ? 0 : 14; Behavior on y { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } } }

    Timer { id: hide; interval: Math.max(2600, text.text.length * 70); onTriggered: toast.shown = false }

    Rectangle {
        id: plate
        width: Math.min(text.implicitWidth + 40, 640)
        height: Style.px(38)
        radius: Style.radius(8)
        color: theme.raised
        border.color: theme.line
        Rectangle {
            width: 3; height: parent.height - 16
            anchors.left: parent.left; anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            radius: 1.5
            color: theme.accent
        }
        Text {
            id: text
            anchors.left: parent.left
            anchors.leftMargin: 22
            anchors.right: parent.right
            anchors.rightMargin: 18
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideRight
            color: theme.foreground
            font.family: Style.font
            font.pixelSize: Style.body
        }
        TapHandler { onTapped: toast.shown = false }
    }
}
