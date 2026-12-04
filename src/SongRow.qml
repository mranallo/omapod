import QtQuick

// One song in the list. The pointer works as SongPointer says.
Item {
    id: row

    required property int index
    required property string songId
    required property string title
    required property string artist
    required property string album
    required property int trackNumber
    required property int length
    required property string art
    required property bool selected

    property Item owner
    readonly property bool showAlbum: owner.columns.album > 0
    readonly property bool showArtist: owner.columns.artist > 0

    width: ListView.view ? ListView.view.width : 0
    height: Style.rowHeight

    function flash() { flashAnim.restart() }

    Rectangle {
        id: plate
        anchors.fill: parent
        radius: Style.radius(5)
        color: row.selected ? theme.selected : mouse.containsMouse ? theme.surface : "transparent"
        Behavior on color { ColorAnimation { duration: 90 } }
    }
    Rectangle {
        id: flashPlate
        anchors.fill: parent
        radius: plate.radius
        color: theme.accent
        opacity: 0
        SequentialAnimation {
            id: flashAnim
            NumberAnimation { target: flashPlate; property: "opacity"; to: 0.32; duration: 120 }
            NumberAnimation { target: flashPlate; property: "opacity"; to: 0; duration: 1100; easing.type: Easing.OutCubic }
        }
    }
    Rectangle {
        visible: row.owner.cursorRow === row.index && !row.selected
        anchors.fill: parent
        radius: plate.radius
        color: "transparent"
        border.color: theme.line
    }

    Row {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 12
        spacing: 12

        Item {
            width: row.owner.columns.lead
            height: parent.height
            visible: width > 0
            Text {
                visible: row.owner.numbered
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: row.owner.playlistView ? (row.index + 1) : (row.trackNumber > 0 ? row.trackNumber : "")
                color: row.selected ? theme.accent : theme.faint
                font.family: Style.font
                font.pixelSize: Style.small
            }
            AlbumCover {
                visible: !row.owner.numbered
                anchors.verticalCenter: parent.verticalCenter
                width: Style.px(24); height: Style.px(24)
                cornerRadius: Style.radius(3)
                art: row.art
                title: row.album
                artist: row.artist
            }
        }
        Text {
            width: row.owner.columns.title
            anchors.verticalCenter: parent.verticalCenter
            text: row.title
            elide: Text.ElideRight
            color: theme.foreground
            font.family: Style.font
            font.pixelSize: Style.body
            font.weight: row.selected ? Font.DemiBold : Font.Normal
        }
        Text {
            visible: row.showArtist
            width: row.owner.columns.artist
            anchors.verticalCenter: parent.verticalCenter
            text: row.artist
            elide: Text.ElideRight
            color: theme.dim
            font.family: Style.font
            font.pixelSize: Style.body
        }
        Text {
            visible: row.showAlbum
            width: row.owner.columns.album
            anchors.verticalCenter: parent.verticalCenter
            text: row.album
            elide: Text.ElideRight
            color: theme.dim
            font.family: Style.font
            font.pixelSize: Style.body
        }
        Text {
            width: row.owner.columns.time
            anchors.verticalCenter: parent.verticalCenter
            horizontalAlignment: Text.AlignRight
            text: backend.formatLength(row.length)
            color: theme.faint
            font.family: Style.font
            font.pixelSize: Style.small
        }
    }

    SongPointer {
        id: mouse
        anchors.fill: parent
        owner: row.owner
        song: row
        index: row.index
        selected: row.selected
        title: row.title
        art: row.art
        album: row.album
    }
}
