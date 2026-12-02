import QtQuick
import QtQuick.Controls

// The albums, as covers on a shelf. Click one to see its songs; drag one onto
// a playlist to put the whole album there.
FocusScope {
    id: grid

    property Item ghost

    GridView {
        id: view
        anchors.fill: parent
        anchors.rightMargin: -8
        clip: true
        model: backend.albums
        boundsBehavior: Flickable.StopAtBounds
        readonly property int columns: Math.max(2, Math.floor(width / 190))
        cellWidth: Math.floor(width / columns)
        cellHeight: cellWidth + 56
        cacheBuffer: 600
        ScrollBar.vertical: ThinScrollBar {}

        add: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 260 }
            NumberAnimation { property: "scale"; from: 0.92; to: 1; duration: 300; easing.type: Easing.OutBack }
        }
        displaced: Transition {
            NumberAnimation { properties: "x,y"; duration: 260; easing.type: Easing.OutCubic }
        }

        delegate: Item {
            id: tile
            required property string albumKey
            required property string title
            required property string artist
            required property int year
            required property int songs
            required property string art
            width: view.cellWidth
            height: view.cellHeight

            readonly property bool lifted: tap.containsMouse

            AlbumCover {
                id: cover
                x: 10; y: 8
                width: tile.width - 28
                height: width
                art: tile.art
                title: tile.title
                artist: tile.artist
                scale: tile.lifted ? 1.035 : 1
                Behavior on scale { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
            }
            Rectangle {
                // A shadow of sorts: the shelf the cover sits on.
                x: cover.x + 6; width: cover.width - 12
                y: cover.y + cover.height + (tile.lifted ? 6 : 2)
                height: 3
                radius: 1.5
                color: theme.alpha(theme.foreground, tile.lifted ? 0.14 : 0.06)
                Behavior on y { NumberAnimation { duration: 220 } }
            }
            Column {
                x: cover.x
                y: cover.y + cover.height + 12
                width: cover.width
                spacing: 2
                Text {
                    width: parent.width
                    text: tile.title || qsTr("Unknown Album")
                    elide: Text.ElideRight
                    color: theme.foreground
                    font.family: Style.font
                    font.pixelSize: Style.body
                    font.weight: Font.DemiBold
                }
                Text {
                    width: parent.width
                    text: (tile.artist || qsTr("Unknown Artist")) + (tile.year > 0 ? "  ·  " + tile.year : "")
                    elide: Text.ElideRight
                    color: theme.dim
                    font.family: Style.font
                    font.pixelSize: Style.small
                }
            }
            MouseArea {
                id: tap
                anchors.fill: cover
                hoverEnabled: true
                preventStealing: true
                cursorShape: Qt.PointingHandCursor
                property point pressAt
                property bool dragging: false
                onPressed: function(event) { pressAt = Qt.point(event.x, event.y); dragging = false }
                onPositionChanged: function(event) {
                    if (!pressed) return
                    var p = mapToItem(null, event.x, event.y)
                    if (!dragging && Math.abs(event.x - pressAt.x) + Math.abs(event.y - pressAt.y) > 6 && grid.ghost) {
                        dragging = true
                        var ids = backend.albumSongIds(tile.albumKey)
                        grid.ghost.start(ids, tile.title || qsTr("%n songs", "", ids.length), p.x, p.y, tile.art, tile.artist)
                    }
                    if (dragging)
                        grid.ghost.moveTo(p.x, p.y)
                }
                onReleased: {
                    if (dragging) { dragging = false; grid.ghost.finish(); return }
                    backend.showView("album", tile.albumKey)
                }
                onCanceled: if (dragging) { dragging = false; grid.ghost.finish() }
            }
        }
    }

    Text {
        anchors.centerIn: parent
        visible: view.count === 0 && backend.query !== ""
        text: qsTr("No albums match “%1”").arg(backend.query)
        color: theme.dim
        font.family: Style.font
        font.pixelSize: Style.body
    }
}
