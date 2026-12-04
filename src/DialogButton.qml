import QtQuick
import QtQuick.Controls

// A dialog button the way Omarchy's apps draw them (after Omacut's): the
// window's corners, capped small, a bright border on the one with focus, and
// the accent on the primary one. Its mnemonic letter is underlined, and that
// letter presses it, with or without Alt.
Button {
    id: control
    property bool primary: false
    property bool destructive: false
    property string mnemonic: ""

    leftPadding: 16
    rightPadding: 16
    topPadding: 8
    bottomPadding: 8
    focusPolicy: Qt.StrongFocus
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    Keys.onSpacePressed: clicked()

    readonly property color fill: destructive ? theme.urgent : theme.accent
    readonly property string formattedText: {
        var at = mnemonic.length ? text.toLowerCase().indexOf(mnemonic.toLowerCase()) : -1
        return at < 0 ? text : text.slice(0, at) + "<u>" + text.charAt(at) + "</u>" + text.slice(at + 1)
    }

    contentItem: Text {
        text: control.formattedText
        textFormat: Text.StyledText
        color: control.primary ? (control.destructive ? theme.background : theme.accentForeground) : theme.foreground
        font.family: Style.font
        font.pixelSize: Style.body
        font.weight: Font.DemiBold
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        implicitWidth: Style.px(92)
        implicitHeight: Style.px(34)
        radius: Style.radius(4)
        color: control.primary
            ? Qt.darker(control.fill, control.down ? 1.2 : control.hovered ? 1.08 : 1)
            : control.down ? theme.line : control.hovered ? theme.selected : theme.surface
        border.width: control.activeFocus ? 2 : 1
        border.color: control.activeFocus ? theme.foreground
            : control.primary ? Qt.darker(control.fill, 1.15) : theme.line
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
    Shortcut {
        sequences: [control.mnemonic, "Alt+" + control.mnemonic]
        enabled: control.visible && control.mnemonic !== ""
        context: Qt.ApplicationShortcut
        // Q both asks to quit and answers Quit: holding it must not do both.
        autoRepeat: false
        onActivated: control.clicked()
    }
}
