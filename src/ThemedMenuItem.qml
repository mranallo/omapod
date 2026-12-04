import QtQuick
import QtQuick.Controls

// One line of a ThemedMenu: a glyph, the words, and an arrow when it opens
// another menu. A danger item is drawn in the theme's red. Hidden items take
// no room.
MenuItem {
    id: item
    property string glyph: ""
    property bool danger: false

    height: visible ? implicitHeight : 0
    implicitHeight: Style.px(30)
    implicitWidth: Style.px(268)
    leftPadding: 10
    rightPadding: 10
    readonly property color tint: danger ? theme.urgent : theme.foreground

    arrow: Text {
        x: item.mirrored ? 10 : item.width - width - 10
        anchors.verticalCenter: parent.verticalCenter
        visible: item.subMenu !== null
        text: item.mirrored ? "‹" : "›"
        color: theme.dim
        font.family: Style.font
        font.pixelSize: Style.title
    }
    indicator: Item {}
    contentItem: Row {
        spacing: 10
        Text {
            width: 16
            anchors.verticalCenter: parent.verticalCenter
            text: item.glyph
            color: !item.enabled ? theme.faint : item.danger ? item.tint : theme.dim
            font.family: Style.font
            font.pixelSize: Style.title
            horizontalAlignment: Text.AlignHCenter
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            width: item.availableWidth - 26 - (item.subMenu ? 14 : 0)
            text: item.text
            elide: Text.ElideRight
            color: item.enabled ? item.tint : theme.faint
            font.family: Style.font
            font.pixelSize: Style.body
        }
    }
    background: Rectangle {
        radius: Style.radius(5)
        color: item.highlighted ? theme.selected : "transparent"
    }
}
