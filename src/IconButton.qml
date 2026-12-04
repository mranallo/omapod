import QtQuick
import QtQuick.Controls

// A glyph that does something, lit on hover.
AbstractButton {
    id: control
    property string glyph: ""
    property color color: theme.dim
    property color hoverColor: theme.foreground
    property int size: Style.title
    property string tip: ""
    implicitWidth: Style.px(26)
    implicitHeight: Style.px(26)
    focusPolicy: Qt.NoFocus
    hoverEnabled: true
    background: Rectangle {
        radius: Style.radius(4)
        color: control.hovered ? theme.surface : "transparent"
    }
    contentItem: Text {
        text: control.glyph
        color: control.hovered ? control.hoverColor : control.color
        font.family: Style.font
        font.pixelSize: control.size
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
    ToolTip.visible: tip !== "" && hovered
    ToolTip.text: tip
    ToolTip.delay: 600
}
