import QtQuick

// Everything before an iPod is ready, and after it's gone: waiting for one,
// mounting it, reading it, failing to, ejecting it. The wheel flies here and
// sits over the words.
Item {
    id: empty

    readonly property Item wheelSlot: slot
    readonly property string headline: {
        switch (backend.state) {
        case "opening": return qsTr("Reading %1").arg(backend.ipodName)
        case "failed": return qsTr("Couldn't open the iPod")
        case "ejecting": return qsTr("Ejecting %1").arg(backend.ejectedName)
        case "ejected": return qsTr("Safe to unplug")
        default: return backend.mounting !== "" ? qsTr("Mounting %1").arg(backend.mounting) : qsTr("Plug in an iPod")
        }
    }
    readonly property string detail: {
        switch (backend.state) {
        case "opening": return qsTr("Its songs and playlists are on the way.")
        case "failed": return backend.problem
        case "ejecting": return qsTr("Writing the last changes, then letting it go.")
        case "ejected": return qsTr("%1 is ejected. Plug in another iPod, or this one again.").arg(backend.ejectedName)
        default:
            if (backend.problem !== "") return backend.problem
            if (backend.mounting !== "") return qsTr("Asking the system for it.")
            return qsTr("Classic, mini, nano, shuffle and video iPods all work. It shows up here when it's connected.")
        }
    }
    readonly property bool troubled: backend.state === "failed" || (backend.state === "waiting" && backend.problem !== "")

    Item {
        id: slot
        width: 200; height: 200
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -60
    }

    Column {
        anchors.top: slot.bottom
        anchors.topMargin: 34
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(parent.width - 80, 520)
        spacing: 8

        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: empty.headline
            color: empty.troubled ? theme.urgent : theme.foreground
            font.family: Style.font
            font.pixelSize: Style.display
            font.weight: Font.DemiBold
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: empty.detail
            color: theme.dim
            font.family: Style.font
            font.pixelSize: Style.body
            lineHeight: 1.25
        }
        Item { width: 1; height: 10 }
        // More than one iPod, and this one can't be shown: show another.
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8
            visible: backend.ipods.count > 1
            Repeater {
                model: backend.ipods
                PillButton {
                    required property string mount
                    required property string name
                    required property bool current
                    visible: !current
                    glyph: Style.iconUsb
                    text: name
                    onClicked: backend.selectIpod(mount)
                }
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: backend.missingTool !== "" && backend.state === "waiting"
            text: qsTr("%1 isn't installed: songs can be organized, but not added.").arg(backend.missingTool)
            color: theme.urgent
            font.family: Style.font
            font.pixelSize: Style.small
        }
    }

    Text {
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 22
        anchors.horizontalCenter: parent.horizontalCenter
        text: qsTr("?  shortcuts      Q  quit")
        color: theme.faint
        font.family: Style.font
        font.pixelSize: Style.small
    }
}
