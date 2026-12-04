import QtQuick
import QtQuick.Controls

// A labelled button: filled with the accent when it's the main thing to do,
// quiet otherwise.
AbstractButton {
    id: control
    property string glyph: ""
    property bool primary: false
    property string tip: ""
    implicitHeight: Style.px(32)
    // Without words, a square about its glyph.
    implicitWidth: text === "" ? implicitHeight + 4 : row.implicitWidth + 26
    focusPolicy: Qt.NoFocus
    hoverEnabled: true

    background: Rectangle {
        radius: Style.radius(5)
        color: control.primary
            ? (control.down ? Qt.darker(theme.accent, 1.18) : control.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent)
            : (control.down ? theme.line : control.hovered ? theme.raised : theme.surface)
        border.width: control.primary ? 0 : 1
        border.color: theme.line
        Behavior on color { ColorAnimation { duration: 120 } }
    }
    contentItem: Item {
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 7
            Text {
                visible: control.glyph !== ""
                text: control.glyph
                color: control.primary ? theme.accentForeground : theme.dim
                font.family: Style.font
                font.pixelSize: Style.title
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                visible: control.text !== ""
                text: control.text
                color: control.primary ? theme.accentForeground : theme.foreground
                font.family: Style.font
                font.pixelSize: Style.body
                font.weight: Font.DemiBold
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
    ToolTip.visible: tip !== "" && hovered
    ToolTip.text: tip
    ToolTip.delay: 600
}
