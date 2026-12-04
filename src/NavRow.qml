import QtQuick
import QtQuick.Controls

// One row of the sidebar: a place in the library or a playlist. Playlists
// take songs dragged onto them, and music files from outside, and rename in
// place.
Item {
    id: row

    property string glyph: ""
    property string label: ""
    property string count: ""
    property bool current: false
    property bool acceptsDrops: false
    property bool editable: false
    property bool cursor: false
    readonly property bool dropHovered: drop.containsDrag
    readonly property bool editing: field.visible

    signal clicked()
    signal renamed(string name)
    signal songsDropped(var ids)
    signal filesDropped(var urls)
    signal menuRequested(real x, real y)

    width: ListView.view ? ListView.view.width : (parent ? parent.width : 0)
    height: Style.px(32)

    function startRename() {
        if (!editable) return
        field.text = label
        field.visible = true
        field.forceActiveFocus()
        field.selectAll()
    }

    Rectangle {
        id: plate
        anchors.fill: parent
        radius: Style.radius(5)
        color: row.dropHovered ? theme.selected
             : row.current ? theme.selected
             : mouse.containsMouse || row.cursor ? theme.surface : "transparent"
        border.width: row.dropHovered ? 1.5 : 0
        border.color: theme.accent
        scale: row.dropHovered ? 1.035 : 1
        Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.OutBack } }
        Behavior on color { ColorAnimation { duration: 120 } }
    }

    Text {
        id: glyphText
        x: 10
        anchors.verticalCenter: parent.verticalCenter
        width: Style.px(20)
        text: row.glyph
        color: row.current || row.dropHovered ? theme.accent : theme.dim
        font.family: Style.font
        font.pixelSize: Style.title
    }

    Text {
        anchors.left: glyphText.right
        anchors.leftMargin: 6
        anchors.right: countText.left
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        visible: !field.visible
        text: row.label
        elide: Text.ElideRight
        color: row.current ? theme.foreground : theme.mix(theme.foreground, theme.background, 0.12)
        font.family: Style.font
        font.pixelSize: Style.body
        font.weight: row.current ? Font.DemiBold : Font.Normal
    }

    Text {
        id: countText
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        text: row.count
        color: theme.faint
        font.family: Style.font
        font.pixelSize: Style.small
    }

    TextField {
        id: field
        visible: false
        anchors.left: glyphText.right
        anchors.leftMargin: 2
        anchors.right: parent.right
        anchors.rightMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        height: Style.px(26)
        padding: 4
        font.family: Style.font
        font.pixelSize: Style.body
        color: theme.foreground
        selectionColor: theme.alpha(theme.accent, 0.45)
        selectedTextColor: theme.foreground
        background: Rectangle { color: theme.background; border.color: theme.accent; radius: Style.radius(4) }
        onAccepted: { row.renamed(text); visible = false }
        Keys.onEscapePressed: visible = false
        onActiveFocusChanged: if (!activeFocus && visible) { row.renamed(text); visible = false }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: !field.visible
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: function(event) {
            if (event.button === Qt.RightButton) row.menuRequested(event.x, event.y)
            else row.clicked()
        }
        onDoubleClicked: function(event) { if (event.button === Qt.LeftButton) row.startRename() }
    }

    DropArea {
        id: drop
        anchors.fill: parent
        enabled: row.acceptsDrops
        keys: ["omapod/songs", "text/uri-list"]
        onDropped: function(event) {
            if (event.hasUrls) {
                row.filesDropped(event.urls)
            } else if (event.source && event.source.ids) {
                row.songsDropped(event.source.ids)
            }
            event.acceptProposedAction()
        }
    }
}
