import QtQuick
import QtQuick.Controls

// A question over the dimmed window, answered from the keyboard or the mouse
// (after Omacut's). Focus starts on initialFocus; the arrows and Tab move it
// between the buttons; Return, Enter or Space presses the focused one; a
// button's underlined letter presses that one; Escape or a click outside
// dismisses it.
Rectangle {
    id: dialog
    anchors.fill: parent
    color: theme.alpha(theme.dark ? "#000000" : theme.foreground, theme.dark ? 0.6 : 0.35)
    visible: false
    opacity: visible ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: 140 } }
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    readonly property int forward: LayoutMirroring.enabled ? -1 : 1

    property string title: ""
    property string message: ""
    property string glyph: Style.iconAlert
    // Each {text, mnemonic, primary, destructive}.
    property var buttons: []
    property int initialFocus: 0
    property var onChoice: null
    signal chosen(int index)
    signal dismissed()

    // Shows the question; answer(index) is called with the button chosen, or
    // -1 when it's dismissed.
    function ask(title, message, buttons, initialFocus, answer) {
        dialog.title = title
        dialog.message = message
        dialog.buttons = buttons
        dialog.initialFocus = initialFocus || 0
        dialog.onChoice = answer
        dialog.visible = true
        focusButton(dialog.initialFocus)
    }
    function close(index) {
        if (!visible) return
        visible = false
        var answer = onChoice
        onChoice = null
        if (answer) answer(index)
        if (index < 0) dismissed(); else chosen(index)
    }
    function focusButton(index) {
        var count = buttonRepeater.count
        if (count) buttonRepeater.itemAt((index + count) % count).forceActiveFocus()
    }

    Keys.onEscapePressed: close(-1)

    MouseArea {
        anchors.fill: parent
        onClicked: dialog.close(-1)
    }

    DialogPanel {
        anchors.centerIn: parent
        width: Math.max(column.width, 300) + 56
        height: column.height + 44
        scale: dialog.visible ? 1 : 0.96
        Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

        MouseArea { anchors.fill: parent }

        Column {
            id: column
            anchors.centerIn: parent
            spacing: 8

            Row {
                spacing: 10
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: dialog.glyph
                    color: theme.accent
                    font.family: Style.font
                    font.pixelSize: Style.px(20)
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: dialog.title
                    color: theme.foreground
                    font.family: Style.font
                    font.pixelSize: Style.title + 1
                    font.weight: Font.DemiBold
                }
            }
            Text {
                width: Math.min(implicitWidth, dialog.width - 200, 460)
                text: dialog.message
                color: theme.dim
                font.family: Style.font
                font.pixelSize: Style.body
                wrapMode: Text.WordWrap
                lineHeight: 1.2
                bottomPadding: 14
            }
            Row {
                anchors.right: parent.right
                spacing: 10
                Repeater {
                    id: buttonRepeater
                    model: dialog.buttons
                    DialogButton {
                        required property var modelData
                        required property int index
                        text: modelData.text
                        mnemonic: dialog.visible ? (modelData.mnemonic || "") : ""
                        primary: modelData.primary === true
                        destructive: modelData.destructive === true
                        onClicked: dialog.close(index)
                        Keys.onLeftPressed: dialog.focusButton(index - dialog.forward)
                        Keys.onRightPressed: dialog.focusButton(index + dialog.forward)
                        Keys.onBacktabPressed: dialog.focusButton(index - 1)
                        Keys.onTabPressed: dialog.focusButton(index + 1)
                        Keys.onEscapePressed: dialog.close(-1)
                    }
                }
            }
        }
    }
}
