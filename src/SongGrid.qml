import QtQuick
import QtQuick.Controls

// The songs of whatever is shown, as covers, for the views that list songs.
// Picking, dragging and the menu work as in the list (SongTable); in a
// playlist, dragging picked songs between covers moves them.
FocusScope {
    id: grid

    property Item ghost
    readonly property bool playlistView: backend.view === "playlist"
    readonly property bool numbered: playlistView || backend.view === "album"
    readonly property bool canReorder: playlistView && backend.query === ""
    readonly property int cursorRow: backend.songs.cursor
    property int dropRow: -1
    readonly property alias view: view

    signal menuRequested(Item row, real x, real y)

    function beginDrag(x, y, title, art, artist) {
        if (!ghost) return
        var ids = backend.songs.selectedIds()
        ghost.start(ids, ids.length === 1 ? title : qsTr("%n songs", "", ids.length), x, y, art, artist)
    }
    // Where a drop at (x, y) in the grid puts songs: before the cover under
    // it, or after it past its middle.
    function dropRowAt(x, y) {
        var cx = Math.max(0, Math.min(view.width - 1, x))
        var row = view.indexAt(cx, y + view.contentY)
        if (row < 0) return y + view.contentY < 0 ? 0 : view.count
        var item = view.itemAtIndex(row)
        if (item && cx > item.x + item.width / 2) row += 1
        return row
    }
    function moveDrag(x, y) {
        if (!ghost) return
        ghost.moveTo(x, y)
        if (canReorder) {
            var p = view.mapFromItem(null, x, y)
            if (p.x < 0 || p.x > view.width || p.y < -10 || p.y > view.height + 10) { dropRow = -1; return }
            dropRow = dropRowAt(p.x, p.y)
            scroller.direction = p.y < 30 ? -1 : p.y > view.height - 30 ? 1 : 0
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
    function walk(step, extend) {
        backend.songs.moveCursor(step, extend)
        view.positionViewAtIndex(backend.songs.cursor, GridView.Contain)
    }

    Timer {
        id: scroller
        property int direction: 0
        interval: 16; repeat: true
        running: direction !== 0
        onTriggered: view.contentY = Math.max(0, Math.min(view.contentHeight - view.height, view.contentY + direction * 9))
    }

    GridView {
        id: view
        anchors.fill: parent
        anchors.rightMargin: -8
        clip: true
        model: backend.songs
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true
        readonly property int columns: Math.max(2, Math.floor(width / Style.px(170)))
        cellWidth: Math.floor(width / columns)
        cellHeight: cellWidth + 30 + Style.body + Style.small
        cacheBuffer: 600
        ScrollBar.vertical: ThinScrollBar {}

        delegate: SongTile { owner: grid }

        add: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 260 }
            NumberAnimation { property: "scale"; from: 0.92; to: 1; duration: 300; easing.type: Easing.OutBack }
        }
        remove: Transition {
            NumberAnimation { property: "opacity"; to: 0; duration: 180 }
        }
        displaced: Transition {
            NumberAnimation { properties: "x,y"; duration: 260; easing.type: Easing.OutCubic }
            NumberAnimation { property: "opacity"; to: 1; duration: 120 }
        }
    }

    // Where the dragged songs will land: a bar between two covers.
    Rectangle {
        id: marker
        visible: grid.dropRow >= 0 && view.count > 0 && at !== null
        readonly property Item at: grid.dropRow >= 0 && view.count > 0 ? view.itemAtIndex(Math.min(grid.dropRow, view.count - 1)) : null
        readonly property bool after: grid.dropRow >= view.count
        width: 2; radius: 1
        color: theme.accent
        x: at ? (after ? at.x + at.width - 12 : at.x + 2) - view.contentX : 0
        y: at ? at.y - view.contentY + 6 : 0
        height: at ? at.width - 20 : 0
        Rectangle { x: -3; y: -3; width: 8; height: 8; radius: 4; color: theme.accent }
    }

    Connections {
        target: backend
        function onArrived(ids) {
            for (var i = 0; i < view.count; i++) {
                var item = view.itemAtIndex(i)
                if (item && ids.indexOf(item.songId) >= 0) item.flash()
            }
        }
    }

    // Keyboard: arrows walk the covers, Shift stretches the pick.
    Keys.onLeftPressed: function(event) { grid.walk(Qt.application.layoutDirection === Qt.RightToLeft ? 1 : -1, event.modifiers & Qt.ShiftModifier) }
    Keys.onRightPressed: function(event) { grid.walk(Qt.application.layoutDirection === Qt.RightToLeft ? -1 : 1, event.modifiers & Qt.ShiftModifier) }
    Keys.onUpPressed: function(event) { grid.walk(-view.columns, event.modifiers & Qt.ShiftModifier) }
    Keys.onDownPressed: function(event) { grid.walk(view.columns, event.modifiers & Qt.ShiftModifier) }
    Keys.onPressed: function(event) {
        if (event.key === Qt.Key_PageDown || event.key === Qt.Key_PageUp) {
            var step = view.columns * Math.max(1, Math.floor(view.height / view.cellHeight))
            grid.walk(event.key === Qt.Key_PageDown ? step : -step, event.modifiers & Qt.ShiftModifier)
            event.accepted = true
        } else if (event.key === Qt.Key_Home || event.key === Qt.Key_End) {
            grid.walk(event.key === Qt.Key_End ? view.count : -view.count, event.modifiers & Qt.ShiftModifier)
            event.accepted = true
        }
    }
}
