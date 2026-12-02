import QtQuick
import QtQuick.Window

// An album's cover: its art from the iPod, or, without one, a cover made
// from the theme's own colors and the album's initials, so a library without
// art still looks like a shelf of records.
Item {
    id: cover

    property string art: ""
    property string title: ""
    property string artist: ""
    property int pixelSize: Math.round(width * 0.3)
    property real cornerRadius: Style.radius(6)

    readonly property int seed: {
        var s = (title + "\u001f" + artist), h = 7
        for (var i = 0; i < s.length; i++) h = (h * 31 + s.charCodeAt(i)) % 100003
        return h
    }
    readonly property var swatches: theme.swatches
    readonly property color first: swatches.length ? swatches[seed % swatches.length] : theme.accent
    readonly property color second: swatches.length > 1 ? swatches[(seed + 1 + seed % (swatches.length - 1)) % swatches.length] : theme.dim
    readonly property string initials: {
        var out = ""
        var words = (title || artist || "?").split(/\s+/)
        for (var i = 0; i < words.length && out.length < 2; i++) {
            // The first letter or digit of each word; punctuation doesn't count.
            for (var j = 0; j < words[i].length; j++) {
                var c = words[i].charAt(j)
                if (/[A-Za-z0-9]/.test(c) || c.charCodeAt(0) > 127) { out += c; break }
            }
        }
        return (out || "?").toUpperCase()
    }

    Rectangle {
        id: placeholder
        anchors.fill: parent
        radius: cover.cornerRadius
        clip: true
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: theme.mix(cover.first, theme.background, 0.35) }
            GradientStop { position: 1; color: theme.mix(cover.second, theme.background, 0.55) }
        }
        visible: image.status !== Image.Ready

        // Grooves, as on a record.
        Repeater {
            model: 3
            Rectangle {
                required property int index
                readonly property real d: cover.width * (1.7 - index * 0.38)
                width: d; height: d; radius: d / 2
                x: cover.width * 0.62 - d / 2
                y: cover.height * 0.66 - d / 2
                color: "transparent"
                border.width: Math.max(1, cover.width / 90)
                border.color: Qt.rgba(1, 1, 1, 0.08)
            }
        }
        Text {
            visible: cover.width >= 36
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: Math.round(cover.width * 0.09)
            text: cover.initials
            color: Qt.rgba(1, 1, 1, 0.82)
            font.family: Style.font
            font.pixelSize: cover.pixelSize
            font.weight: Font.DemiBold
        }
    }

    Image {
        id: image
        anchors.fill: parent
        // The provider crops and rounds the art, so it shows the same on
        // every renderer.
        source: cover.art && cover.width > 0
                ? "image://art/" + cover.art + "?r=" + (cover.cornerRadius / cover.width).toFixed(3) : ""
        // In steps, so a cover growing on hover doesn't ask for its art again.
        readonly property int side: Math.max(64, Math.ceil(cover.width * Screen.devicePixelRatio / 64) * 64)
        sourceSize: Qt.size(side, side)
        asynchronous: true
        smooth: true
        mipmap: true
        opacity: status === Image.Ready ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 220 } }
    }
}
