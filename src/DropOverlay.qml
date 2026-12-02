import QtQuick

// Music dragged in from a file manager: the content dims, the wheel flies to
// the middle, and says where the songs will go. Playlists in the sidebar take
// drops on their own.
Item {
    id: overlay

    property bool accepting: true
    readonly property bool active: drop.containsDrag
    readonly property Item wheelSlot: slot
    readonly property string target: backend.view === "playlist" ? backend.viewTitle : backend.ipodName

    DropArea {
        id: drop
        anchors.fill: parent
        enabled: overlay.accepting
        keys: ["text/uri-list"]
        onDropped: function(event) {
            if (!event.hasUrls) return
            backend.addUrls(event.urls, backend.view === "playlist" ? backend.viewId : "")
            event.acceptProposedAction()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: theme.alpha(theme.background, 0.95)
        opacity: overlay.active ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 180 } }

        // The target, outlined in marching dashes.
        Rectangle {
            id: frame
            anchors.fill: parent
            anchors.margins: 18
            radius: Style.radius(14)
            color: "transparent"
            border.color: theme.alpha(theme.accent, 0.5)
            border.width: 2
        }
    }

    Item {
        id: slot
        width: 168; height: 168
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -30
    }

    Column {
        anchors.top: slot.bottom
        anchors.topMargin: 26
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 6
        opacity: overlay.active ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Drop to add to %1").arg(overlay.target)
            color: theme.foreground
            font.family: Style.font
            font.pixelSize: Style.heading
            font.weight: Font.DemiBold
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Songs and folders · anything the iPod can't play is converted")
            color: theme.dim
            font.family: Style.font
            font.pixelSize: Style.small
        }
    }
}
