import QtQuick

// What follows the pointer while songs are dragged: a little stack of covers
// and what's being carried. Playlists in the sidebar, and the "New playlist"
// row, take it.
Item {
    id: ghost

    property var ids: []
    property string label: ""
    property string art: ""
    property string artTitle: ""
    readonly property bool dragging: Drag.active
    // The drop target under the pointer, if any, so the badge can say so.
    property bool overTarget: false

    width: 1; height: 1
    z: 1000
    Drag.keys: ["omapod/songs"]
    Drag.hotSpot: Qt.point(0, 0)
    Drag.dragType: Drag.Internal
    Drag.supportedActions: Qt.CopyAction
    Drag.proposedAction: Qt.CopyAction
    Drag.onTargetChanged: overTarget = Drag.target !== null

    function start(songIds, text, x, y, cover, coverTitle) {
        ids = songIds
        label = text
        art = cover || ""
        artTitle = coverTitle || text
        ghost.x = x; ghost.y = y
        Drag.active = true
    }
    function moveTo(x, y) { ghost.x = x; ghost.y = y }
    // Whether something took the songs.
    function finish() {
        var action = Drag.drop()
        Drag.active = false
        ids = []
        return action !== Qt.IgnoreAction
    }

    Item {
        id: card
        x: 14; y: 10
        width: pill.width; height: pill.height
        opacity: ghost.dragging ? 1 : 0
        scale: ghost.dragging ? (ghost.overTarget ? 1.06 : 1) : 0.8
        Behavior on opacity { NumberAnimation { duration: 120 } }
        Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.OutBack } }

        // Cards fanned behind the first one when there's more than a song.
        Repeater {
            model: Math.min(2, Math.max(0, ghost.ids.length - 1))
            Rectangle {
                required property int index
                x: 6 + index * 3; y: 6 - (index + 1) * 3
                width: 30; height: 30
                radius: Style.radius(4)
                color: theme.raised
                border.color: theme.line
                rotation: (index + 1) * 6
            }
        }
        Rectangle {
            id: pill
            width: content.width + 20
            height: Style.px(42)
            radius: Style.radius(8)
            color: theme.raised
            border.color: ghost.overTarget ? theme.accent : theme.line
            border.width: ghost.overTarget ? 2 : 1

            Row {
                id: content
                x: 6
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10
                AlbumCover {
                    width: 30; height: 30
                    cornerRadius: Style.radius(4)
                    art: ghost.art
                    title: ghost.artTitle
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, Style.px(220))
                    text: ghost.label
                    elide: Text.ElideRight
                    color: theme.foreground
                    font.family: Style.font
                    font.pixelSize: Style.body
                    font.weight: Font.DemiBold
                }
            }
            // How many, as a badge on the corner.
            Rectangle {
                visible: ghost.ids.length > 1
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: -7
                width: Math.max(height, count.implicitWidth + 10)
                height: Style.px(20)
                radius: height / 2
                color: theme.accent
                Text {
                    id: count
                    anchors.centerIn: parent
                    text: ghost.ids.length
                    color: theme.accentForeground
                    font.family: Style.font
                    font.pixelSize: Style.small
                    font.weight: Font.Bold
                }
            }
        }
    }
}
