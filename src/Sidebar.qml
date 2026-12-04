import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The iPod, as a panel: its name over the wheel, how full it is, the other
// iPods plugged in, its library and its playlists, and what it's doing.
Rectangle {
    id: side

    readonly property Item wheelSlot: hero.wheelSlot
    property alias playlistList: lists
    signal ejectRequested()
    signal ejectIpodRequested(string mount, string name, bool adding, int done)
    signal playlistMenuRequested(string id, Item row, real x, real y)

    color: theme.mix(theme.background, theme.foreground, theme.dark ? 0.025 : 0.02)

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: theme.line
    }

    function renamePlaylist(id) {
        var row = lists.model ? lists.itemAtIndex(backend.playlists.rowOf(id)) : null
        if (row) {
            lists.positionViewAtIndex(backend.playlists.rowOf(id), ListView.Contain)
            row.startRename()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 14
        anchors.rightMargin: 15
        spacing: 0

        Hero {
            id: hero
            Layout.fillWidth: true
            Layout.topMargin: 6
            renamable: backend.state === "ready" && backend.writable
            caption: backend.adding ? qsTr("Adding %1 of %2").arg(Math.min(backend.addDone + 1, backend.addTotal)).arg(backend.addTotal)
                   : backend.ipodName
            captionColor: backend.adding ? theme.accent : theme.dim
        }

        Text {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 4
            text: backend.ipodModel
            color: theme.faint
            font.family: Style.font
            font.pixelSize: Style.small
        }

        CapacityStrip {
            Layout.fillWidth: true
            Layout.topMargin: 16
            Layout.leftMargin: 4
            Layout.rightMargin: 4
        }

        // More than one iPod plugged in: all of them, to switch between and
        // to drop songs on.
        SectionLabel {
            visible: backend.ipods.count > 1
            Layout.topMargin: 22
            Layout.bottomMargin: 6
            text: qsTr("IPODS")
        }
        Column {
            visible: backend.ipods.count > 1
            Layout.fillWidth: true
            spacing: 1
            Repeater {
                model: backend.ipods
                IpodRow {
                    onEjectRequested: function(mount, name, adding, done) { side.ejectIpodRequested(mount, name, adding, done) }
                }
            }
        }

        SectionLabel {
            Layout.topMargin: 22
            Layout.bottomMargin: 6
            text: qsTr("LIBRARY")
        }

        NavRow {
            Layout.fillWidth: true
            glyph: Style.iconSongs
            label: qsTr("Songs")
            count: backend.songCount.toLocaleString(Qt.locale(), 'f', 0)
            current: backend.view === "songs"
            acceptsDrops: true
            onClicked: backend.showView("songs")
            onFilesDropped: function(urls) { backend.addUrls(urls) }
        }
        NavRow {
            Layout.fillWidth: true
            glyph: Style.iconAlbums
            label: qsTr("Albums")
            count: backend.albumCount.toLocaleString(Qt.locale(), 'f', 0)
            current: backend.view === "albums" || backend.view === "album"
            onClicked: backend.showView("albums")
        }
        NavRow {
            Layout.fillWidth: true
            visible: backend.audiobookCount > 0
            glyph: Style.iconAudiobooks
            label: qsTr("Audiobooks")
            count: backend.audiobookCount.toLocaleString(Qt.locale(), 'f', 0)
            current: backend.view === "audiobooks"
            onClicked: backend.showView("audiobooks")
        }
        NavRow {
            Layout.fillWidth: true
            visible: backend.podcastCount > 0
            glyph: Style.iconPodcasts
            label: qsTr("Podcasts")
            count: backend.podcastCount.toLocaleString(Qt.locale(), 'f', 0)
            current: backend.view === "podcasts"
            onClicked: backend.showView("podcasts")
        }
        NavRow {
            Layout.fillWidth: true
            visible: backend.videoCount > 0
            glyph: Style.iconVideos
            label: qsTr("Videos")
            count: backend.videoCount.toLocaleString(Qt.locale(), 'f', 0)
            current: backend.view === "videos"
            onClicked: backend.showView("videos")
        }

        Item {
            visible: backend.playlistsSupported
            Layout.fillWidth: true
            Layout.topMargin: 20
            Layout.bottomMargin: 6
            implicitHeight: playlistsLabel.implicitHeight
            SectionLabel {
                id: playlistsLabel
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("PLAYLISTS")
            }
            IconButton {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: Style.px(22); implicitHeight: Style.px(22)
                glyph: Style.iconPlus
                size: Style.px(14)
                tip: qsTr("New playlist (N)")
                onClicked: side.newPlaylist([])
            }
        }

        ListView {
            id: lists
            visible: backend.playlistsSupported
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: backend.playlists
            spacing: 1
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ThinScrollBar {}

            add: Transition {
                NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 220 }
                NumberAnimation { property: "x"; from: -16; to: 0; duration: 260; easing.type: Easing.OutCubic }
            }
            remove: Transition {
                NumberAnimation { property: "opacity"; to: 0; duration: 160 }
            }
            displaced: Transition {
                NumberAnimation { properties: "y"; duration: 200; easing.type: Easing.OutCubic }
            }

            delegate: NavRow {
                id: listRow
                required property string playlistId
                required property string name
                required property int songs
                required property int index
                glyph: Style.iconPlaylist
                label: name
                count: songs > 0 ? songs.toLocaleString(Qt.locale(), 'f', 0) : ""
                current: backend.view === "playlist" && backend.viewId === playlistId
                acceptsDrops: true
                editable: true
                onClicked: backend.showView("playlist", playlistId)
                onRenamed: function(text) { backend.renamePlaylist(playlistId, text) }
                onSongsDropped: function(ids) { backend.addToPlaylist(playlistId, ids) }
                onFilesDropped: function(urls) { backend.addUrls(urls, playlistId) }
                onMenuRequested: function(x, y) { side.playlistMenuRequested(playlistId, listRow, x, y) }
            }

            footer: NavRow {
                id: newRow
                glyph: Style.iconPlus
                label: qsTr("New playlist")
                acceptsDrops: true
                onClicked: side.newPlaylist([])
                onSongsDropped: function(ids) { side.newPlaylist(ids) }
                onFilesDropped: function(urls) {
                    var id = backend.createPlaylist("", [])
                    backend.addUrls(urls, id)
                }
            }
        }

        // The first two shuffles play one list: every song, in order.
        Item {
            visible: !backend.playlistsSupported
            Layout.fillWidth: true
            Layout.fillHeight: true
            Text {
                x: 10
                y: 20
                width: parent.width - 20
                wrapMode: Text.WordWrap
                text: qsTr("This shuffle has no playlists: it plays every song on it, in the order Songs lists them.")
                color: theme.faint
                font.family: Style.font
                font.pixelSize: Style.small
                lineHeight: 1.2
            }
        }

        StatusCard {
            Layout.fillWidth: true
            Layout.topMargin: 10
            onEjectRequested: side.ejectRequested()
        }
    }

    // A new playlist goes straight to naming it.
    function newPlaylist(ids) {
        var id = backend.createPlaylist("", ids)
        if (!id) return
        Qt.callLater(function() { renamePlaylist(id) })
    }
}
