import QtQuick

// A caption bent over the title, as the World Clock arches its city above
// "World Clock". Letters sit on a circle whose curve is set by `rise`, the
// height the middle stands above the ends over the item's width.
Item {
    id: arc

    property string text: ""
    property color color: theme.dim
    property int pixelSize: Style.caption
    property real rise: 7
    property real tracking: 2.2

    implicitHeight: metrics.height + rise + 2

    FontMetrics { id: metrics; font.family: Style.font; font.pixelSize: arc.pixelSize; font.weight: Font.DemiBold }

    readonly property real step: metrics.advanceWidth("M") + tracking
    readonly property real radius: (width * width / 4 + rise * rise) / (2 * Math.max(0.5, rise))
    readonly property real span: step * text.length

    Repeater {
        model: arc.text.length
        Text {
            required property int index
            readonly property real along: (index + 0.5) * arc.step - arc.span / 2
            readonly property real theta: along / arc.radius
            text: arc.text.charAt(index)
            color: arc.color
            font.family: Style.font
            font.pixelSize: arc.pixelSize
            font.weight: Font.DemiBold
            x: arc.width / 2 + arc.radius * Math.sin(theta) - width / 2
            y: arc.radius * (1 - Math.cos(theta))
            rotation: theta * 180 / Math.PI
        }
    }
}
