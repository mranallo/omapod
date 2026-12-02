import QtQuick
import QtQuick.Controls

// "oma [wheel] POD" under the iPod's name, arched, the way the World Clock
// sets "World [globe] Clock" under its city. The wheel itself travels around
// the window; this only holds its place. Clicking the name renames the iPod.
Column {
    id: hero

    property string caption: ""
    property color captionColor: theme.dim
    property bool renamable: false
    readonly property Item wheelSlot: slot
    readonly property bool renaming: nameField.visible

    spacing: 2

    Item {
        width: parent.width
        height: arcText.implicitHeight

        ArcText {
            id: arcText
            anchors.fill: parent
            visible: !nameField.visible
            text: hero.caption.toUpperCase()
            color: captionHover.hovered && hero.renamable ? theme.foreground : hero.captionColor
            HoverHandler { id: captionHover; cursorShape: hero.renamable ? Qt.PointingHandCursor : Qt.ArrowCursor }
            TapHandler { enabled: hero.renamable; onTapped: hero.startRename() }
        }

        TextField {
            id: nameField
            visible: false
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(parent.width, 220)
            horizontalAlignment: Text.AlignHCenter
            font.family: Style.font
            font.pixelSize: Style.small
            color: theme.foreground
            padding: 2
            background: Rectangle {
                color: theme.surface
                border.color: theme.accent
                radius: Style.radius(4)
            }
            onAccepted: { backend.renameIpod(text); visible = false }
            Keys.onEscapePressed: visible = false
            onActiveFocusChanged: if (!activeFocus) visible = false
        }
    }

    function startRename() {
        nameField.text = backend.ipodName
        nameField.visible = true
        nameField.forceActiveFocus()
        nameField.selectAll()
    }

    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 10

        TitleWord { text: "oma" }
        Item {
            id: slot
            anchors.verticalCenter: parent.verticalCenter
            width: Math.round(Style.display * 2)
            height: width
        }
        TitleWord { text: "POD" }
    }

    component TitleWord: Text {
        anchors.verticalCenter: parent.verticalCenter
        textFormat: Text.PlainText
        color: theme.foreground
        font.family: Style.font
        font.pixelSize: Style.display
        font.weight: Font.DemiBold
        font.letterSpacing: 1
    }
}
