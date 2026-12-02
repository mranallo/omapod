import QtQuick
import QtQuick.Controls

// What can be done with the picked songs: put them in a playlist, new or
// old, take them out of this one, or off the iPod.
ThemedMenu {
    id: menu

    property var ids: []
    property var rows: []
    readonly property bool inPlaylist: backend.view === "playlist"
    signal newPlaylistRequested(var ids)
    signal removeRequested(var ids)

    function openFor(item, x, y) {
        ids = backend.songs.selectedIds()
        rows = backend.songs.selectedRows()
        popup(item, x, y)
    }

    ThemedMenuItem {
        text: menu.ids.length === 1 ? qsTr("New playlist from this song") : qsTr("New playlist from %n songs", "", menu.ids.length)
        glyph: Style.iconPlus
        enabled: backend.writable
        onTriggered: menu.newPlaylistRequested(menu.ids)
    }

    ThemedMenu {
        id: addTo
        title: qsTr("Add to playlist")
        icon.name: Style.iconPlaylist
        enabled: backend.playlists.count > 0 && backend.writable
        Instantiator {
            model: backend.playlists
            delegate: Action {
                required property string playlistId
                required property string name
                text: name
                icon.name: Style.iconPlaylist
                onTriggered: backend.addToPlaylist(playlistId, menu.ids)
            }
            onObjectAdded: function(index, object) { addTo.insertAction(index, object) }
            onObjectRemoved: function(index, object) { addTo.removeAction(object) }
        }
    }

    MenuSeparator {
        contentItem: Rectangle { implicitHeight: 1; color: theme.line }
    }

    ThemedMenuItem {
        visible: menu.inPlaylist
        enabled: backend.writable
        text: qsTr("Remove from “%1”").arg(backend.viewTitle)
        glyph: Style.iconClose
        onTriggered: backend.removeFromPlaylist(backend.viewId, menu.rows)
    }
    ThemedMenuItem {
        text: qsTr("Delete from the iPod…")
        glyph: Style.iconDelete
        danger: true
        enabled: backend.writable
        onTriggered: menu.removeRequested(menu.ids)
    }
}
