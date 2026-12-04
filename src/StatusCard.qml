import QtQuick
import QtQuick.Controls

// The bottom of the sidebar: how adding is going while it is, and otherwise
// whether everything is on the iPod yet, with the way out (Eject).
Item {
    id: card
    implicitHeight: backend.adding ? progress.implicitHeight : idle.implicitHeight
    Behavior on implicitHeight { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

    signal ejectRequested()

    Rectangle {
        id: progress
        width: parent.width
        implicitHeight: column.implicitHeight + 24
        radius: Style.radius(6)
        color: theme.surface
        border.color: theme.line
        opacity: backend.adding ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 200 } }

        Column {
            id: column
            x: 12; y: 12
            width: parent.width - 24
            spacing: 6

            Item {
                width: parent.width
                height: heading.implicitHeight
                Text {
                    id: heading
                    text: qsTr("Adding %1 of %2").arg(Math.min(backend.addDone + 1, backend.addTotal)).arg(backend.addTotal)
                    color: theme.foreground
                    font.family: Style.font
                    font.pixelSize: Style.body
                    font.weight: Font.DemiBold
                }
                IconButton {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    implicitWidth: Style.px(22); implicitHeight: Style.px(22)
                    glyph: Style.iconClose
                    size: Style.px(13)
                    tip: qsTr("Stop adding (Esc)")
                    onClicked: backend.cancelAdding()
                }
            }
            Text {
                width: parent.width
                text: backend.addCurrent || qsTr("Getting ready…")
                elide: Text.ElideRight
                color: theme.dim
                font.family: Style.font
                font.pixelSize: Style.small
            }
            Rectangle {
                width: parent.width
                height: 4
                radius: Style.radius(2)
                color: theme.line
                Rectangle {
                    height: parent.height
                    radius: parent.radius
                    color: theme.accent
                    width: backend.addTotal > 0 ? parent.width * backend.addDone / backend.addTotal : 0
                    Behavior on width { NumberAnimation { duration: 380; easing.type: Easing.OutCubic } }
                }
            }
        }
    }

    Item {
        id: idle
        width: parent.width
        implicitHeight: Style.px(34)
        opacity: backend.adding ? 0 : 1
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 200 } }

        readonly property bool failed: backend.saveError !== ""
        readonly property bool pending: backend.saving || backend.unsaved

        Text {
            id: stateGlyph
            x: 10
            anchors.verticalCenter: parent.verticalCenter
            text: idle.failed ? Style.iconAlert : idle.pending ? "◌" : Style.iconCheck
            color: idle.failed ? theme.urgent : idle.pending ? theme.dim : theme.accent
            font.family: Style.font
            font.pixelSize: Style.px(14)
            RotationAnimation on rotation {
                running: idle.pending && !idle.failed
                from: 0; to: 360; duration: 1200; loops: Animation.Infinite
            }
            onTextChanged: rotation = 0
        }
        Text {
            anchors.left: stateGlyph.right
            anchors.leftMargin: 8
            anchors.right: eject.left
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideRight
            text: idle.failed ? backend.saveError : idle.pending ? qsTr("Saving…") : qsTr("All saved")
            color: idle.failed ? theme.urgent : theme.dim
            font.family: Style.font
            font.pixelSize: Style.small
            ToolTip.visible: idle.failed && statusHover.hovered
            ToolTip.text: backend.saveError
            HoverHandler { id: statusHover }
        }
        PillButton {
            id: eject
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            implicitHeight: Style.px(28)
            glyph: Style.iconEject
            text: qsTr("Eject")
            tip: qsTr("Eject the iPod (E)")
            onClicked: card.ejectRequested()
        }
    }
}
