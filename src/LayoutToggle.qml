import QtQuick
import QtQuick.Controls

// Covers or a list: how the view shows what's in it (V switches).
Rectangle {
    id: toggle

    property bool grid: false
    signal picked(bool grid)

    implicitWidth: row.implicitWidth + 6
    implicitHeight: Style.px(32)
    radius: Style.radius(5)
    color: theme.surface
    border.color: theme.line

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 2
        Choice { glyph: Style.iconList; on: !toggle.grid; tip: qsTr("Show as a list (V)"); onClicked: toggle.picked(false) }
        Choice { glyph: Style.iconGrid; on: toggle.grid; tip: qsTr("Show as covers (V)"); onClicked: toggle.picked(true) }
    }

    component Choice: AbstractButton {
        id: choice
        property string glyph
        property bool on: false
        property string tip
        implicitWidth: Style.px(30)
        implicitHeight: toggle.implicitHeight - 6
        focusPolicy: Qt.NoFocus
        hoverEnabled: true
        background: Rectangle {
            radius: Style.radius(4)
            color: choice.on ? theme.selected : choice.hovered ? theme.raised : "transparent"
            Behavior on color { ColorAnimation { duration: 120 } }
        }
        contentItem: Text {
            text: choice.glyph
            color: choice.on ? theme.accent : choice.hovered ? theme.foreground : theme.dim
            font.family: Style.font
            font.pixelSize: Style.title
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        ToolTip.visible: tip !== "" && hovered
        ToolTip.text: tip
        ToolTip.delay: 600
    }
}
