import QtQuick
import QtQuick.Shapes

// The iPod's click wheel: the window's mark, the way the World Clock has its
// globe. Its thumb (the lit patch a finger makes) follows the pointer, runs
// round while the iPod is busy, and spins in when one arrives; a ring round
// the edge fills as music goes on.
Item {
    id: wheel

    property real progress: -1          // 0..1 shows the ring; below 0 hides it
    property bool busy: false
    property bool interactive: true
    property bool labels: width >= 96
    property color body: theme.raised
    property color edge: theme.line
    property color glow: theme.accent
    property color hub: theme.background
    property real thumbAngle: -90       // degrees, 0 is three o'clock
    property real thumbSpan: 54
    readonly property bool hovered: hover.hovered
    default property alias content: center.data

    signal clicked()

    implicitWidth: 40
    implicitHeight: width

    // Turns that land where the thumb was, like the globe spinning in.
    function spinIn(turns) {
        spin.stop()
        spin.from = thumbAngle - 360 * (turns || 3)
        spin.to = thumbAngle
        spin.restart()
    }

    readonly property real r: width / 2
    readonly property real hubR: r * 0.36
    readonly property real trackR: (r + hubR) / 2
    readonly property bool thumbShown: busy || spin.running || (interactive && hover.hovered)

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            fillColor: wheel.body
            strokeColor: wheel.edge
            strokeWidth: 1
            PathAngleArc { centerX: wheel.r; centerY: wheel.r; radiusX: wheel.r - 0.5; radiusY: wheel.r - 0.5; startAngle: 0; sweepAngle: 360 }
        }

        // The thumb: a soft patch of light on the wheel's track.
        ShapePath {
            fillColor: "transparent"
            strokeColor: Qt.rgba(wheel.glow.r, wheel.glow.g, wheel.glow.b, 0.55 * thumbFade.value)
            strokeWidth: (wheel.r - wheel.hubR) * 0.62
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: wheel.r; centerY: wheel.r
                radiusX: wheel.trackR; radiusY: wheel.trackR
                startAngle: wheel.thumbAngle - wheel.thumbSpan / 2
                sweepAngle: wheel.thumbSpan
            }
        }

        // Progress round the rim.
        ShapePath {
            fillColor: "transparent"
            strokeColor: wheel.progress >= 0 ? wheel.glow : "transparent"
            strokeWidth: Math.max(2, wheel.r * 0.09)
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: wheel.r; centerY: wheel.r
                radiusX: wheel.r - Math.max(2, wheel.r * 0.09) / 2 - 1
                radiusY: wheel.r - Math.max(2, wheel.r * 0.09) / 2 - 1
                startAngle: -90
                sweepAngle: 360 * Math.max(0.001, Math.min(1, ringValue.value))
            }
        }

        ShapePath {
            fillColor: wheel.hub
            strokeColor: wheel.edge
            strokeWidth: 1
            PathAngleArc { centerX: wheel.r; centerY: wheel.r; radiusX: wheel.hubR; radiusY: wheel.hubR; startAngle: 0; sweepAngle: 360 }
        }
    }

    QtObject { id: ringValue; property real value: Math.max(0, wheel.progress)
        Behavior on value { NumberAnimation { duration: 420; easing.type: Easing.OutCubic } } }
    QtObject { id: thumbFade; property real value: wheel.thumbShown ? 1 : 0
        Behavior on value { NumberAnimation { duration: 260 } } }

    // MENU, back, forward and play, as printed on the wheel; dots when small.
    Repeater {
        model: [
            { a: -90, t: "MENU" }, { a: 180, t: "⏮" }, { a: 0, t: "⏭" }, { a: 90, t: "⏯" }
        ]
        Item {
            required property var modelData
            readonly property real rad: modelData.a * Math.PI / 180
            x: wheel.r + Math.cos(rad) * wheel.trackR - width / 2
            y: wheel.r + Math.sin(rad) * wheel.trackR - height / 2
            width: wheel.labels ? label.implicitWidth : dot.width
            height: wheel.labels ? label.implicitHeight : dot.height
            Text {
                id: label
                visible: wheel.labels
                text: parent.modelData.t
                color: theme.dim
                font.family: Style.font
                font.pixelSize: Math.max(8, Math.round(wheel.r * 0.13))
                font.weight: Font.DemiBold
                font.letterSpacing: 1
            }
            Rectangle {
                id: dot
                visible: !wheel.labels
                width: Math.max(2, wheel.r * 0.1); height: width; radius: width / 2
                color: theme.faint
            }
        }
    }

    Item {
        id: center
        x: wheel.r - wheel.hubR; y: wheel.r - wheel.hubR
        width: wheel.hubR * 2; height: width
    }

    NumberAnimation {
        id: spin
        target: wheel; property: "thumbAngle"
        duration: 1250; easing.type: Easing.OutQuart
    }

    // Round and round while busy.
    readonly property bool orbiting: busy && !spin.running
    onOrbitingChanged: {
        if (orbiting) {
            orbit.from = thumbAngle
            orbit.to = thumbAngle + 360
            orbit.restart()
        } else {
            orbit.stop()
        }
    }
    Component.onCompleted: if (orbiting) { orbit.from = thumbAngle; orbit.to = thumbAngle + 360; orbit.restart() }
    NumberAnimation {
        id: orbit
        target: wheel; property: "thumbAngle"
        duration: 1400; loops: Animation.Infinite
    }

    // The thumb follows a pointer over the wheel, as a finger would.
    HoverHandler {
        id: hover
        enabled: wheel.interactive
        cursorShape: Qt.PointingHandCursor
        onPointChanged: {
            if (!hovered || wheel.busy || spin.running) return
            var dx = point.position.x - wheel.r, dy = point.position.y - wheel.r
            if (dx * dx + dy * dy < wheel.hubR * wheel.hubR) return
            var a = Math.atan2(dy, dx) * 180 / Math.PI
            // Shortest way round, so it never whips across.
            var d = ((a - wheel.thumbAngle) % 360 + 540) % 360 - 180
            wheel.thumbAngle += d
        }
    }
    TapHandler {
        enabled: wheel.interactive
        onTapped: wheel.clicked()
    }
    Behavior on thumbAngle {
        enabled: !spin.running && !orbit.running
        NumberAnimation { duration: 90; easing.type: Easing.OutCubic }
    }
}
