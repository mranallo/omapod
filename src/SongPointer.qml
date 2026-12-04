import QtQuick

// What the pointer does to a song, in the list or the grid alike. Pressing
// picks it (Ctrl and Shift add to the pick); dragging takes the picked songs
// to a playlist, or to another place in this one; right-clicking asks what to
// do with them. The owner (SongTable or SongGrid) carries the drag.
MouseArea {
    id: mouse

    required property Item owner
    required property Item song
    required property int index
    required property bool selected
    required property string title
    required property string art
    required property string album

    hoverEnabled: true
    preventStealing: true
    acceptedButtons: Qt.LeftButton | Qt.RightButton
    property point pressAt
    property bool dragging: false
    property bool pressedSelected: false

    onPressed: function(event) {
        owner.forceActiveFocus()
        pressAt = Qt.point(event.x, event.y)
        dragging = false
        pressedSelected = selected
        if (event.button === Qt.RightButton) {
            backend.songs.pressForDrag(index)
            return
        }
        // A plain press on a picked song waits: it may be the start of a
        // drag of the whole pick.
        if (event.modifiers & (Qt.ShiftModifier | Qt.ControlModifier) || !selected)
            backend.songs.click(index, event.modifiers)
    }
    onPositionChanged: function(event) {
        if (!pressed || event.buttons !== Qt.LeftButton) return
        var p = mapToItem(null, event.x, event.y)
        if (!dragging && Math.abs(event.x - pressAt.x) + Math.abs(event.y - pressAt.y) > 6) {
            dragging = true
            backend.songs.pressForDrag(index)
            owner.beginDrag(p.x, p.y, title, art, album)
        }
        if (dragging)
            owner.moveDrag(p.x, p.y)
    }
    onReleased: function(event) {
        if (dragging) {
            dragging = false
            owner.endDrag()
            return
        }
        if (event.button === Qt.LeftButton && pressedSelected && !(event.modifiers & (Qt.ShiftModifier | Qt.ControlModifier)))
            backend.songs.click(index, 0)
    }
    onCanceled: if (dragging) { dragging = false; owner.endDrag() }
    onClicked: function(event) {
        if (event.button === Qt.RightButton)
            owner.menuRequested(song, event.x + x, event.y + y)
    }
}
