import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What's being looked at, how much of it there is, and the two things to do
// from anywhere: find a song, and add music.
Item {
    id: header

    property alias search: searchField
    property bool grid: false
    signal renameRequested()
    signal searchLeft()
    signal layoutPicked(bool grid)

    readonly property bool album: backend.view === "album"
    readonly property bool playlist: backend.view === "playlist"
    readonly property string title: {
        switch (backend.view) {
        case "songs": return qsTr("Songs")
        case "albums": return qsTr("Albums")
        case "audiobooks": return qsTr("Audiobooks")
        case "podcasts": return qsTr("Podcasts")
        case "videos": return qsTr("Videos")
        default: return backend.viewTitle || qsTr("Unknown Album")
        }
    }
    readonly property string subtitle: {
        if (backend.view === "albums")
            return qsTr("%n albums", "", backend.albums.count)
        var parts = []
        parts.push(qsTr("%n songs", "", backend.songs.count))
        if (backend.songs.count > 0) {
            parts.push(backend.formatTotal(backend.songs.totalLength))
            parts.push(backend.formatSize(backend.songs.totalSize))
        }
        return parts.join("  ·  ")
    }

    readonly property string byline: {
        var parts = []
        if (backend.viewArtist) parts.push(backend.viewArtist)
        if (backend.viewYear > 0) parts.push(backend.viewYear)
        return parts.join("  ·  ")
    }

    implicitHeight: Style.px(album ? 132 : 76)
    // Short of room, the title keeps it: the buttons go to their glyphs.
    readonly property bool narrow: width < Style.px(album ? 980 : 860)

    RowLayout {
        anchors.fill: parent
        spacing: 18

        AlbumCover {
            visible: header.album
            Layout.preferredWidth: Style.px(112)
            Layout.preferredHeight: Style.px(112)
            Layout.alignment: Qt.AlignVCenter
            art: backend.viewArt
            title: backend.viewTitle
            artist: backend.viewArtist
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 4

            // Back to the shelf.
            Text {
                visible: header.album
                text: (Qt.application.layoutDirection === Qt.RightToLeft ? "›  " : "‹  ") + qsTr("ALBUMS")
                color: backHover.hovered ? theme.accent : theme.faint
                font.family: Style.font
                font.pixelSize: Style.caption
                font.weight: Font.DemiBold
                font.letterSpacing: 1.6
                HoverHandler { id: backHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: backend.showView("albums") }
            }
            Text {
                Layout.fillWidth: true
                text: header.title
                elide: Text.ElideRight
                color: theme.foreground
                font.family: Style.font
                font.pixelSize: Style.heading
                font.weight: Font.DemiBold
                HoverHandler { enabled: header.playlist; cursorShape: Qt.IBeamCursor }
                TapHandler { enabled: header.playlist; onDoubleTapped: header.renameRequested() }
            }
            Text {
                Layout.fillWidth: true
                visible: header.album && header.byline !== ""
                text: header.byline
                elide: Text.ElideRight
                color: theme.foreground
                font.family: Style.font
                font.pixelSize: Style.body
            }
            Text {
                Layout.fillWidth: true
                text: header.subtitle
                elide: Text.ElideRight
                color: theme.dim
                font.family: Style.font
                font.pixelSize: Style.small
            }
        }

        LayoutToggle {
            Layout.alignment: Qt.AlignVCenter
            grid: header.grid
            onPicked: function(grid) { header.layoutPicked(grid) }
        }

        SongSearch {
            id: searchField
            Layout.preferredWidth: Math.min(Style.px(260), header.width * (header.narrow ? 0.24 : 0.3))
            Layout.alignment: Qt.AlignVCenter
            hint: qsTr("Search  /")
            text: backend.query
            onTextChanged: backend.query = text
            onLeave: header.searchLeft()
        }

        Row {
            Layout.alignment: Qt.AlignVCenter
            spacing: 6
            PillButton {
                primary: true
                glyph: Style.iconPlus
                text: header.narrow ? "" : qsTr("Add music")
                tip: qsTr("Add songs to the iPod (Space)")
                enabled: backend.writable
                onClicked: backend.addMusic()
            }
            PillButton {
                glyph: Style.iconFolder
                text: ""
                tip: qsTr("Add a folder of music (Shift+A)")
                enabled: backend.writable
                onClicked: backend.addFolder()
            }
        }
    }
}
