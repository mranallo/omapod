import QtQuick
import QtQuick.Controls

// Rename or delete a playlist. Deleting can be undone, so it doesn't ask.
ThemedMenu {
    id: menu

    property string playlistId: ""
    signal renameRequested(string id)

    function openFor(id, item, x, y) {
        playlistId = id
        popup(item, x, y)
    }

    ThemedMenuItem {
        text: qsTr("Rename")
        glyph: Style.iconPencil
        onTriggered: menu.renameRequested(menu.playlistId)
    }
    ThemedMenuItem {
        text: qsTr("Delete playlist")
        glyph: Style.iconDelete
        danger: true
        onTriggered: backend.deletePlaylist(menu.playlistId)
    }
}
