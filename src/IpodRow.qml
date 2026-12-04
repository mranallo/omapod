import QtQuick
import QtQuick.Controls

// One plugged-in iPod in the sidebar's list. Clicking shows it; songs
// dragged onto another iPod are copied there, and music files dropped on one
// go onto it.
Item {
    id: row

    required property string mount
    required property string name
    required property string model
    required property string status
    required property bool current
    required property bool writable
    required property bool shuffle
    required property int addDone
    required property int addTotal
    required property bool saving
    required property bool unsaved
    required property double free

    readonly property bool ready: status === "ready"
    readonly property bool adding: addTotal > 0
    readonly property bool takesSongs: ready && writable && !current
    readonly property bool dropHovered: drop.containsDrag

    signal ejectRequested(string mount, string name, bool adding, int done)

    width: parent ? parent.width : 0
    height: Style.px(32)

    Rectangle {
        anchors.fill: parent
        radius: Style.radius(5)
        color: row.dropHovered || row.current ? theme.selected
             : rowHover.hovered ? theme.surface : "transparent"
        border.width: row.dropHovered ? 1.5 : 0
        border.color: theme.accent
        scale: row.dropHovered ? 1.035 : 1
        Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.OutBack } }
        Behavior on color { ColorAnimation { duration: 120 } }
    }

    IpodGlyph {
        id: glyph
        x: 12
        anchors.verticalCenter: parent.verticalCenter
        shuffle: row.shuffle
        color: row.current || row.dropHovered ? theme.accent : theme.dim
        opacity: row.status === "ejecting" ? 0.45 : 1
    }

    Text {
        anchors.left: glyph.right
        anchors.leftMargin: 10
        anchors.right: side.left
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        text: row.name
        elide: Text.ElideRight
        color: row.current ? theme.foreground : theme.mix(theme.foreground, theme.background, 0.12)
        font.family: Style.font
        font.pixelSize: Style.body
        font.weight: row.current ? Font.DemiBold : Font.Normal
    }

    // Sees the pointer anywhere on the row, the Eject button included, so
    // showing the button never changes what's under the pointer.
    HoverHandler { id: rowHover }

    // What it's doing, or how much room it has; Eject when pointed at.
    Item {
        id: side
        z: 1
        anchors.right: parent.right
        anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(eject.visible ? eject.width : 0, note.visible ? note.implicitWidth + 4 : 0)
        height: parent.height

        Text {
            id: note
            anchors.right: parent.right
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            visible: !eject.visible
            text: row.adding ? qsTr("%1 of %2").arg(Math.min(row.addDone + 1, row.addTotal)).arg(row.addTotal)
                : row.status === "opening" ? qsTr("Reading…")
                : row.status === "ejecting" ? qsTr("Ejecting…")
                : row.status === "failed" ? Style.iconAlert
                : row.saving || row.unsaved ? qsTr("Saving…")
                : qsTr("%1 free").arg(backend.formatSize(row.free))
            color: row.adding ? theme.accent : row.status === "failed" ? theme.urgent : theme.faint
            font.family: Style.font
            font.pixelSize: Style.small
        }
        IconButton {
            id: eject
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            implicitWidth: Style.px(24); implicitHeight: Style.px(24)
            visible: rowHover.hovered && (row.ready || row.status === "failed")
            glyph: Style.iconEject
            size: Style.px(14)
            tip: qsTr("Eject %1").arg(row.name)
            onClicked: row.ejectRequested(row.mount, row.name, row.adding, row.addDone)
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: backend.selectIpod(row.mount)
        ToolTip.visible: containsMouse && !row.current && row.ready
        ToolTip.delay: 900
        ToolTip.text: qsTr("%1 · drag songs here to copy them to it").arg(row.model)
    }

    DropArea {
        id: drop
        anchors.fill: parent
        enabled: row.ready && row.writable
        keys: ["omapod/songs", "text/uri-list"]
        onEntered: function(event) {
            // Its own songs are already on it.
            if (!event.hasUrls && row.current) event.accepted = false
        }
        onDropped: function(event) {
            if (event.hasUrls) {
                backend.addUrlsToIpod(row.mount, event.urls)
            } else if (event.source && event.source.ids && row.takesSongs) {
                backend.copyToIpod(row.mount, event.source.ids)
            }
            event.acceptProposedAction()
        }
    }
}
