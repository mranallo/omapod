import QtQuick

// A little iPod, drawn rather than taken from the font (it has none): a
// screen over a click wheel, or, for a shuffle, the square with its ring of
// buttons.
Item {
    id: glyph

    property bool shuffle: false
    property color color: theme.dim

    implicitWidth: 16
    implicitHeight: 18

    Rectangle {
        anchors.centerIn: parent
        width: glyph.shuffle ? 14 : 11
        height: glyph.shuffle ? 14 : 17
        radius: glyph.shuffle ? 3.5 : 2.5
        color: "transparent"
        border.width: 1.5
        border.color: glyph.color

        // The classic's screen.
        Rectangle {
            visible: !glyph.shuffle
            x: 2.5; y: 2.5
            width: parent.width - 5
            height: 5
            radius: 1
            color: glyph.color
        }
        // The wheel, or the shuffle's ring.
        Rectangle {
            readonly property real d: glyph.shuffle ? 8 : 6
            width: d; height: d; radius: d / 2
            anchors.horizontalCenter: parent.horizontalCenter
            y: glyph.shuffle ? (parent.height - d) / 2 : parent.height - d - 2.25
            color: "transparent"
            border.width: 1.5
            border.color: glyph.color
        }
    }
}
