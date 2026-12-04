import QtQuick
import QtQuick.Controls

// The songs of whatever is shown, in columns that share out the width. In a
// playlist, dragging picked songs moves them; anywhere, dragging them onto a
// playlist in the sidebar adds them there.
FocusScope {
    id: table

    property Item ghost
    readonly property bool playlistView: backend.view === "playlist"
    readonly property bool albumView: backend.view === "album"
    readonly property bool numbered: playlistView || albumView
    // An album of one artist needs no artist column; a compilation does.
    readonly property bool albumArtists: albumView && backend.viewSeveralArtists
    readonly property bool canReorder: playlistView && backend.query === ""
    readonly property int cursorRow: backend.songs.cursor
    property int dropRow: -1
    readonly property alias list: list

    signal menuRequested(Item row, real x, real y)

    // Title gets the most; artist and album split what's left.
    readonly property var columns: {
        var w = list.width - 8 - 12
        var lead = Style.px(numbered ? 26 : 24)
        var time = Style.px(64)
        var gaps = 12 * (!albumView ? 4 : albumArtists ? 3 : 2)
        var rest = Math.max(100, w - lead - time - gaps)
        if (albumView && !albumArtists) return { lead: lead, title: rest, artist: 0, album: 0, time: time }
        if (albumView) {
            var named = Math.round(rest * 0.6)
            return { lead: lead, title: named, artist: rest - named, album: 0, time: time }
        }
        var title = Math.round(rest * 0.42)
        var artist = Math.round(rest * 0.28)
        return { lead: lead, title: title, artist: artist, album: rest - title - artist, time: time }
    }

    function beginDrag(x, y, title, art, artist) {
        if (!ghost) return
        var ids = backend.songs.selectedIds()
        ghost.start(ids, ids.length === 1 ? title : qsTr("%n songs", "", ids.length), x, y, art, artist)
    }
    function moveDrag(x, y) {
        if (!ghost) return
        ghost.moveTo(x, y)
        if (canReorder) {
            var p = list.mapFromItem(null, x, y)
            if (p.x < 0 || p.x > list.width || p.y < -10 || p.y > list.height + 10) { dropRow = -1; return }
            var row = list.indexAt(8, p.y + list.contentY)
            if (row < 0) row = p.y + list.contentY < 0 ? 0 : list.count
            else {
                var item = list.itemAtIndex(row)
                if (item && p.y + list.contentY > item.y + item.height / 2) row += 1
            }
            dropRow = row
            // Near an edge, the list scrolls to let a song go further.
            scroller.direction = p.y < 30 ? -1 : p.y > list.height - 30 ? 1 : 0
        }
    }
    function endDrag() {
        scroller.direction = 0
        if (!ghost) return
        var landed = ghost.finish()
        if (!landed && canReorder && dropRow >= 0)
            backend.moveInPlaylist(backend.viewId, backend.songs.selectedRows(), dropRow)
        dropRow = -1
    }

    Timer {
        id: scroller
        property int direction: 0
        interval: 16; repeat: true
        running: direction !== 0
        onTriggered: list.contentY = Math.max(0, Math.min(list.contentHeight - list.height, list.contentY + direction * 9))
    }

    // Column names.
    Row {
        id: heads
        x: 8; width: parent.width - 20
        height: Style.px(26)
        spacing: 12
        visible: list.count > 0
        HeadText { width: table.columns.lead; text: table.numbered ? "#" : ""; horizontalAlignment: Text.AlignRight }
        HeadText { width: table.columns.title; text: qsTr("TITLE") }
        HeadText { width: table.columns.artist; visible: width > 0; text: qsTr("ARTIST") }
        HeadText { width: table.columns.album; visible: width > 0; text: qsTr("ALBUM") }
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
        model: backend.songs
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true
        cacheBuffer: 400
        ScrollBar.vertical: ThinScrollBar {}

        delegate: SongRow { owner: table }

        add: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 260 }
            NumberAnimation { property: "x"; from: 28; to: 0; duration: 340; easing.type: Easing.OutCubic }
        }
        remove: Transition {
            NumberAnimation { property: "opacity"; to: 0; duration: 180 }
            NumberAnimation { property: "x"; to: -18; duration: 180 }
        }
        displaced: Transition {
            NumberAnimation { properties: "x,y"; duration: 220; easing.type: Easing.OutCubic }
            NumberAnimation { property: "opacity"; to: 1; duration: 120 }
        }

        // Where the dragged songs will land.
        Rectangle {
            visible: table.dropRow >= 0
            x: 4; width: parent.width - 8; height: 2
            radius: 1
            color: theme.accent
            y: {
                if (table.dropRow < 0) return 0
                var item = list.itemAtIndex(Math.min(table.dropRow, list.count - 1))
                if (!item) return 0
                return (table.dropRow >= list.count ? item.y + item.height : item.y) - list.contentY - 1
            }
            Rectangle { x: -3; y: -3; width: 8; height: 8; radius: 4; color: theme.accent }
        }
    }

    Connections {
        target: backend
        function onArrived(ids) {
            for (var i = 0; i < list.count; i++) {
                var item = list.itemAtIndex(i)
                if (item && ids.indexOf(item.songId) >= 0) item.flash()
            }
        }
    }

    // Keyboard: arrows walk the list, Shift stretches the pick.
    Keys.onUpPressed: function(event) { backend.songs.moveCursor(-1, event.modifiers & Qt.ShiftModifier); list.positionViewAtIndex(backend.songs.cursor, ListView.Contain) }
    Keys.onDownPressed: function(event) { backend.songs.moveCursor(1, event.modifiers & Qt.ShiftModifier); list.positionViewAtIndex(backend.songs.cursor, ListView.Contain) }
    Keys.onPressed: function(event) {
        if (event.key === Qt.Key_PageDown || event.key === Qt.Key_PageUp) {
            var step = Math.max(1, Math.floor(list.height / Style.rowHeight) - 1)
            backend.songs.moveCursor(event.key === Qt.Key_PageDown ? step : -step, event.modifiers & Qt.ShiftModifier)
            list.positionViewAtIndex(backend.songs.cursor, ListView.Contain)
            event.accepted = true
        } else if (event.key === Qt.Key_Home || event.key === Qt.Key_End) {
            backend.songs.moveCursor(event.key === Qt.Key_End ? list.count : -list.count, event.modifiers & Qt.ShiftModifier)
            list.positionViewAtIndex(backend.songs.cursor, ListView.Contain)
            event.accepted = true
        }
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
