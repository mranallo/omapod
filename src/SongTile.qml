import QtQuick

// One song in the grid: its cover, large, with its title and artist beneath.
// The pointer works as SongPointer says, the same as in the list.
Item {
    id: tile

    required property int index
    required property string songId
    required property string title
    required property string artist
    required property string album
    required property int trackNumber
    required property string art
    required property bool selected

    property Item owner

    width: GridView.view ? GridView.view.cellWidth : 0
    height: GridView.view ? GridView.view.cellHeight : 0

    readonly property bool lifted: mouse.containsMouse && !mouse.dragging
    readonly property bool cursor: owner && owner.cursorRow === index

    function flash() { flashAnim.restart() }

    // The pick, behind the cover and its words.
    Rectangle {
        id: plate
        x: 4; y: 2
        width: parent.width - 16
        height: parent.height - 6
        radius: Style.radius(8)
        color: tile.selected ? theme.selected : "transparent"
        border.color: tile.cursor && !tile.selected ? theme.line : "transparent"
        Behavior on color { ColorAnimation { duration: 90 } }
    }
    Rectangle {
        id: flashPlate
        anchors.fill: plate
        radius: plate.radius
        color: theme.accent
        opacity: 0
        SequentialAnimation {
            id: flashAnim
            NumberAnimation { target: flashPlate; property: "opacity"; to: 0.32; duration: 120 }
            NumberAnimation { target: flashPlate; property: "opacity"; to: 0; duration: 1100; easing.type: Easing.OutCubic }
        }
    }

    AlbumCover {
        id: cover
        x: 10; y: 8
        width: tile.width - 28
        height: width
        art: tile.art
        title: tile.album
        artist: tile.artist
        scale: tile.lifted ? 1.035 : 1
        Behavior on scale { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

        // Its place in the playlist or album, as the list numbers it.
        Rectangle {
            visible: tile.owner && tile.owner.numbered && number.text !== ""
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: 6
            width: Math.max(height, number.implicitWidth + 10)
            height: number.implicitHeight + 4
            radius: Style.radius(4)
            color: theme.alpha(theme.background, 0.82)
            Text {
                id: number
                anchors.centerIn: parent
                text: !tile.owner ? "" : tile.owner.playlistView ? (tile.index + 1) : (tile.trackNumber > 0 ? tile.trackNumber : "")
                color: tile.selected ? theme.accent : theme.dim
                font.family: Style.font
                font.pixelSize: Style.small
                font.weight: Font.DemiBold
            }
        }
    }
    Column {
        x: cover.x
        y: cover.y + cover.height + 10
        width: cover.width
        spacing: 2
        Text {
            width: parent.width
            text: tile.title
            elide: Text.ElideRight
            color: theme.foreground
            font.family: Style.font
            font.pixelSize: Style.body
            font.weight: Font.DemiBold
        }
        Text {
            width: parent.width
            text: tile.artist || qsTr("Unknown Artist")
            elide: Text.ElideRight
            color: theme.dim
            font.family: Style.font
            font.pixelSize: Style.small
        }
    }

    SongPointer {
        id: mouse
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        owner: tile.owner
        song: tile
        index: tile.index
        selected: tile.selected
        title: tile.title
        art: tile.art
        album: tile.album
    }
}
