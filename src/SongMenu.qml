import QtQuick
import QtQuick.Controls

// What can be done with the picked songs: put them in a playlist, new or
// old, copy them to another iPod, take them out of this one, or off the iPod.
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
        visible: backend.playlistsSupported
        text: menu.ids.length === 1 ? qsTr("New playlist from this song") : qsTr("New playlist from %n songs", "", menu.ids.length)
        glyph: Style.iconPlus
        enabled: backend.writable
        onTriggered: menu.newPlaylistRequested(menu.ids)
    }

    ThemedMenu {
        id: addTo
        title: qsTr("Add to playlist")
        icon.name: Style.iconPlaylist
        shown: backend.playlistsSupported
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

    // Every other iPod plugged in that can take them, after the two lines
    // above.
    Instantiator {
        model: backend.ipods
        delegate: ThemedMenuItem {
            required property string mount
            required property string name
            required property string status
            required property bool current
            required property bool writable
            visible: !current && status === "ready" && writable
            text: qsTr("Copy to %1").arg(name)
            glyph: Style.iconCopy
            onTriggered: backend.copyToIpod(mount, menu.ids)
        }
        onObjectAdded: function(index, object) { menu.insertItem(2 + index, object) }
        // Taken, not removed: the Instantiator destroys its own lines.
        onObjectRemoved: function(index, object) {
            for (var i = 0; i < menu.count; i++)
                if (menu.itemAt(i) === object) { menu.takeItem(i); return }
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
