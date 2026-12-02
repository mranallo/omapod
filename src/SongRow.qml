import QtQuick

// One song in the list. Pressing picks it (Ctrl and Shift add to the pick);
// dragging takes the picked songs to a playlist, or to another place in this
// one.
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
                width: 24; height: 24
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

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        property point pressAt
        property bool dragging: false
        property bool pressedSelected: false

        onPressed: function(event) {
            row.owner.forceActiveFocus()
            pressAt = Qt.point(event.x, event.y)
            dragging = false
            pressedSelected = row.selected
            if (event.button === Qt.RightButton) {
                backend.songs.pressForDrag(row.index)
                return
            }
            // A plain press on a picked song waits: it may be the start of a
            // drag of the whole pick.
            if (event.modifiers & (Qt.ShiftModifier | Qt.ControlModifier) || !row.selected)
                backend.songs.click(row.index, event.modifiers)
        }
        onPositionChanged: function(event) {
            if (!pressed || event.buttons !== Qt.LeftButton) return
            var p = mapToItem(null, event.x, event.y)
            if (!dragging && Math.abs(event.x - pressAt.x) + Math.abs(event.y - pressAt.y) > 6) {
                dragging = true
                backend.songs.pressForDrag(row.index)
                row.owner.beginDrag(p.x, p.y, row.title, row.art, row.album)
            }
            if (dragging)
                row.owner.moveDrag(p.x, p.y)
        }
        onReleased: function(event) {
            if (dragging) {
                dragging = false
                row.owner.endDrag()
                return
            }
            if (event.button === Qt.LeftButton && pressedSelected && !(event.modifiers & (Qt.ShiftModifier | Qt.ControlModifier)))
                backend.songs.click(row.index, 0)
        }
        onCanceled: if (dragging) { dragging = false; row.owner.endDrag() }
        onClicked: function(event) {
            if (event.button === Qt.RightButton)
                row.owner.menuRequested(row, event.x, event.y)
        }
    }
}
