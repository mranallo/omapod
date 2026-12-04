import QtQuick
import QtQuick.Controls

// Finds songs by any word of their title, artist, album or genre.
TextField {
    id: field
    implicitHeight: Style.px(32)
    leftPadding: 32
    rightPadding: text.length ? 28 : 10
    font.family: Style.font
    font.pixelSize: Style.body
    color: theme.foreground
    // Material floats a placeholder up as a label; this one stays put.
    property string hint: ""
    selectionColor: theme.alpha(theme.accent, 0.45)
    selectedTextColor: theme.foreground
    verticalAlignment: TextInput.AlignVCenter
    background: Rectangle {
        radius: Style.radius(5)
        color: field.activeFocus ? theme.background : theme.surface
        border.width: 1
        border.color: field.activeFocus ? theme.accent : theme.line
        Behavior on border.color { ColorAnimation { duration: 140 } }
    }
    Text {
        x: field.leftPadding
        anchors.verticalCenter: parent.verticalCenter
        visible: field.text.length === 0 && field.preeditText.length === 0
        text: field.hint
        color: theme.faint
        font: field.font
    }
    Text {
        x: 10
        anchors.verticalCenter: parent.verticalCenter
        text: Style.iconSearch
        color: field.activeFocus ? theme.accent : theme.faint
        font.family: Style.font
        font.pixelSize: Style.title
    }
    IconButton {
        visible: field.text.length > 0
        anchors.right: parent.right
        anchors.rightMargin: 3
        anchors.verticalCenter: parent.verticalCenter
        implicitWidth: Style.px(24); implicitHeight: Style.px(24)
        glyph: Style.iconClose
        size: Style.px(13)
        onClicked: field.clear()
    }
    // Down or Return goes from the search to what it found.
    signal leave()
    Keys.onDownPressed: leave()
    onAccepted: leave()
}
