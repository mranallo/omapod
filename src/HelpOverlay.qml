import QtQuick

// Every shortcut, over the window. Any key or click puts it away.
Rectangle {
    id: help
    anchors.fill: parent
    color: theme.alpha(theme.background, 0.96)
    visible: opacity > 0
    opacity: shown ? 1 : 0
    property bool shown: false
    Behavior on opacity { NumberAnimation { duration: 160 } }

    readonly property var groups: [
        { title: qsTr("Adding"), keys: [
            [qsTr("Space"), qsTr("Add songs")],
            [qsTr("Shift+A"), qsTr("Add a folder")],
            [qsTr("Drop files"), qsTr("Add them, or onto a playlist")],
            [qsTr("Esc"), qsTr("Stop adding")] ] },
        { title: qsTr("Playlists"), keys: [
            [qsTr("N"), qsTr("New playlist from the picked songs")],
            [qsTr("Drag"), qsTr("Songs onto a playlist, or within one")],
            [qsTr("F2"), qsTr("Rename the playlist")],
            [qsTr("Delete"), qsTr("Take songs out of this playlist")],
            [qsTr("Ctrl+Z"), qsTr("Undo")],
            [qsTr("Ctrl+Shift+Z"), qsTr("Redo")] ] },
        { title: qsTr("Library"), keys: [
            [qsTr("1 · 2"), qsTr("Songs · Albums")],
            [qsTr("V"), qsTr("Covers or a list")],
            [qsTr("/  Ctrl+F"), qsTr("Search")],
            [qsTr("Arrows"), qsTr("Move; with Shift, pick more")],
            [qsTr("Ctrl+A"), qsTr("Pick everything shown")],
            [qsTr("Delete"), qsTr("Delete songs from the iPod, after asking")] ] },
        { title: qsTr("The iPod"), keys: [
            [qsTr("E"), qsTr("Eject")],
            [qsTr("Ctrl+Tab"), qsTr("Show the next iPod")],
            [qsTr("Drag"), qsTr("Songs onto another iPod to copy them")],
            [qsTr("?"), qsTr("These shortcuts")],
            [qsTr("Q"), qsTr("Quit")] ] }
    ]

    MouseArea { anchors.fill: parent; onClicked: help.shown = false }

    Column {
        anchors.centerIn: parent
        spacing: 26
        scale: help.shown ? 1 : 0.97
        Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Shortcuts")
            color: theme.foreground
            font.family: Style.font
            font.pixelSize: Style.heading
            font.weight: Font.DemiBold
        }

        Grid {
            columns: help.width > 1460 ? 4 : 2
            columnSpacing: 44
            rowSpacing: 28
            Repeater {
                model: help.groups
                Column {
                    required property var modelData
                    spacing: 9
                    Text {
                        text: modelData.title.toUpperCase()
                        color: theme.accent
                        font.family: Style.font
                        font.pixelSize: Style.caption
                        font.weight: Font.DemiBold
                        font.letterSpacing: 1.6
                    }
                    Repeater {
                        model: modelData.keys
                        Row {
                            required property var modelData
                            spacing: 12
                            Rectangle {
                                width: Math.max(Style.px(92), keyText.implicitWidth + 14)
                                height: Style.px(24)
                                radius: Style.radius(4)
                                color: theme.surface
                                border.color: theme.line
                                Text {
                                    id: keyText
                                    anchors.centerIn: parent
                                    text: modelData[0]
                                    color: theme.foreground
                                    font.family: Style.font
                                    font.pixelSize: Style.small
                                    font.weight: Font.DemiBold
                                }
                            }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                width: Style.px(210)
                                wrapMode: Text.WordWrap
                                text: modelData[1]
                                color: theme.dim
                                font.family: Style.font
                                font.pixelSize: Style.small
                            }
                        }
                    }
                }
            }
        }
    }
}
