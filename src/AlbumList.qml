import QtQuick
import QtQuick.Controls

// The albums as a list: a small cover, then what it is and how long. Click
// one to see its songs; drag one onto a playlist to put the whole album
// there, as on the shelf (AlbumGrid).
FocusScope {
    id: table

    property Item ghost

    // Album gets the most; artist what's left after the numbers.
    readonly property var columns: {
        var w = list.width - 8 - 12
        var lead = Style.px(24)
        var year = Style.px(48)
        var songs = Style.px(64)
        var time = Style.px(72)
        var rest = Math.max(120, w - lead - year - songs - time - 12 * 5)
        var album = Math.round(rest * 0.58)
        return { lead: lead, album: album, artist: rest - album, year: year, songs: songs, time: time }
    }

    Row {
        id: heads
        x: 8; width: parent.width - 20
        height: Style.px(26)
        spacing: 12
        visible: list.count > 0
        HeadText { width: table.columns.lead; text: "" }
        HeadText { width: table.columns.album; text: qsTr("ALBUM") }
        HeadText { width: table.columns.artist; text: qsTr("ARTIST") }
        HeadText { width: table.columns.year; text: qsTr("YEAR"); horizontalAlignment: Text.AlignRight }
        HeadText { width: table.columns.songs; text: qsTr("SONGS"); horizontalAlignment: Text.AlignRight }
        HeadText { width: table.columns.time; text: qsTr("TIME"); horizontalAlignment: Text.AlignRight }
    }
    Rectangle { anchors.top: heads.bottom; width: parent.width; height: 1; color: theme.line; visible: heads.visible }

    ListView {
        id: list
        anchors.top: heads.bottom
        anchors.topMargin: 6
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        model: backend.albums
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true
        cacheBuffer: 400
        ScrollBar.vertical: ThinScrollBar {}

        add: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 260 }
            NumberAnimation { property: "x"; from: 28; to: 0; duration: 340; easing.type: Easing.OutCubic }
        }
        // Moved while it was still arriving: it finishes arriving too.
        displaced: Transition {
            NumberAnimation { properties: "x,y"; duration: 220; easing.type: Easing.OutCubic }
            NumberAnimation { property: "opacity"; to: 1; duration: 120 }
        }

        delegate: Item {
            id: row
            required property string albumKey
            required property string title
            required property string artist
            required property int year
            required property int songs
            required property double length
            required property string art
            width: ListView.view ? ListView.view.width : 0
            height: Style.rowHeight

            Rectangle {
                anchors.fill: parent
                radius: Style.radius(5)
                color: tap.containsMouse ? theme.surface : "transparent"
                Behavior on color { ColorAnimation { duration: 90 } }
            }

            Row {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 12
                spacing: 12

                Item {
                    width: table.columns.lead
                    height: parent.height
                    AlbumCover {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Style.px(24); height: Style.px(24)
                        cornerRadius: Style.radius(3)
                        art: row.art
                        title: row.title
                        artist: row.artist
                    }
                }
                Cell {
                    width: table.columns.album
                    text: row.title || qsTr("Unknown Album")
                    color: theme.foreground
                    font.weight: Font.DemiBold
                }
                Cell {
                    width: table.columns.artist
                    text: row.artist || qsTr("Unknown Artist")
                }
                Cell {
                    width: table.columns.year
                    horizontalAlignment: Text.AlignRight
                    text: row.year > 0 ? row.year : ""
                    color: theme.faint
                    font.pixelSize: Style.small
                }
                Cell {
                    width: table.columns.songs
                    horizontalAlignment: Text.AlignRight
                    text: row.songs.toLocaleString(Qt.locale(), 'f', 0)
                    color: theme.faint
                    font.pixelSize: Style.small
                }
                Cell {
                    width: table.columns.time
                    horizontalAlignment: Text.AlignRight
                    text: backend.formatLength(row.length)
                    color: theme.faint
                    font.pixelSize: Style.small
                }
            }

            AlbumPointer {
                id: tap
                anchors.fill: parent
                ghost: table.ghost
                albumKey: row.albumKey
                title: row.title
                artist: row.artist
                art: row.art
            }
        }
    }

    Text {
        anchors.centerIn: parent
        visible: list.count === 0 && backend.query !== ""
        text: qsTr("No albums match “%1”").arg(backend.query)
        color: theme.dim
        font.family: Style.font
        font.pixelSize: Style.body
    }

    component Cell: Text {
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        elide: Text.ElideRight
        color: theme.dim
        font.family: Style.font
        font.pixelSize: Style.body
    }
    component HeadText: Text {
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        color: theme.faint
        font.family: Style.font
        font.pixelSize: Style.caption
        font.weight: Font.DemiBold
        font.letterSpacing: 1.4
        elide: Text.ElideRight
    }
}
