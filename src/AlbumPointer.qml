import QtQuick

// What the pointer does to an album, on the shelf or in the list alike:
// clicking opens it, dragging takes all its songs (to a playlist, or another
// iPod).
MouseArea {
    id: tap

    required property Item ghost
    required property string albumKey
    required property string title
    required property string artist
    required property string art

    hoverEnabled: true
    preventStealing: true
    cursorShape: Qt.PointingHandCursor
    property point pressAt
    property bool dragging: false
    onPressed: function(event) { pressAt = Qt.point(event.x, event.y); dragging = false }
    onPositionChanged: function(event) {
        if (!pressed) return
        var p = mapToItem(null, event.x, event.y)
        if (!dragging && Math.abs(event.x - pressAt.x) + Math.abs(event.y - pressAt.y) > 6 && ghost) {
            dragging = true
            var ids = backend.albumSongIds(albumKey)
            ghost.start(ids, title || qsTr("%n songs", "", ids.length), p.x, p.y, art, artist)
        }
        if (dragging)
            ghost.moveTo(p.x, p.y)
    }
    onReleased: {
        if (dragging) { dragging = false; ghost.finish(); return }
        backend.showView("album", albumKey)
    }
    onCanceled: if (dragging) { dragging = false; ghost.finish() }
}
