import QtQuick

// What an empty view says: nothing matches the search, the playlist has no
// songs yet, or the iPod has no music yet.
Item {
    id: empty

    readonly property bool searching: backend.query !== ""
    readonly property string headline: {
        if (searching) return qsTr("Nothing matches “%1”").arg(backend.query)
        if (backend.view === "playlist") return qsTr("This playlist is empty")
        if (backend.view === "audiobooks") return qsTr("No audiobooks")
        if (backend.view === "podcasts") return qsTr("No podcasts")
        if (backend.view === "videos") return qsTr("No videos")
        return qsTr("No music yet")
    }
    readonly property string detail: {
        if (searching) return qsTr("Esc clears the search.")
        if (backend.view === "playlist") return qsTr("Drag songs onto it in the sidebar, or drop files here.")
        return qsTr("Press Space or drop songs here. Anything the iPod can't play is converted on the way.")
    }

    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -40
        spacing: 8
        width: Math.min(parent.width - 60, 440)

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: empty.searching ? Style.iconSearch : backend.view === "playlist" ? Style.iconPlaylist : Style.iconSongs
            color: theme.faint
            font.family: Style.font
            font.pixelSize: Style.px(44)
            bottomPadding: 6
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: empty.headline
            elide: Text.ElideRight
            color: theme.foreground
            font.family: Style.font
            font.pixelSize: Style.title + 2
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
        }
        Item { width: 1; height: 8 }
        PillButton {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: !empty.searching && backend.view !== "playlist" && backend.writable
            primary: true
            glyph: Style.iconPlus
            text: qsTr("Add music")
            onClicked: backend.addMusic()
        }
    }
}
