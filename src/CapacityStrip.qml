import QtQuick

// What fills the iPod, as the World Clock draws a day: one strip, a band
// per kind of thing on it, and what's on its way striped in at the end.
// Pointing at a band says what it is.
Item {
    id: strip

    property var usage: backend.usage
    property real capacity: backend.capacity
    property real free: backend.freeSpace
    property real pending: backend.pendingBytes

    implicitHeight: bar.height + 7 + legend.implicitHeight
    property int hovered: -1

    readonly property var labels: ({
        music: qsTr("Music"), audiobooks: qsTr("Audiobooks"), podcasts: qsTr("Podcasts"),
        videos: qsTr("Videos"), other: qsTr("Other files")
    })

    function share(bytes) { return capacity > 0 ? Math.max(0, bytes / capacity) : 0 }
    readonly property real usedShare: {
        var total = 0
        for (var i = 0; i < usage.length; i++) total += share(usage[i].bytes)
        return Math.min(1, total)
    }

    // Segments with a hairline between them, each rounded like the window,
    // so a sliver of something still shows.
    Item {
        id: bar
        width: parent.width
        height: 8
        readonly property real gap: 2
        readonly property int segments: strip.usage.length + (pendingBand.visible ? 1 : 0) + 1
        readonly property real room: width - gap * (segments - 1)
        readonly property real corner: Math.min(height / 2, Style.radius(4))
        function span(bytes) { return bytes > 0 ? Math.max(3, room * strip.share(bytes)) : 0 }

        Row {
            id: bands
            height: parent.height
            spacing: bar.gap
            Repeater {
                model: strip.usage
                Rectangle {
                    required property var modelData
                    required property int index
                    height: bar.height
                    width: bar.span(modelData.bytes)
                    visible: width > 0
                    radius: bar.corner
                    color: Style.kindColor(modelData.kind)
                    opacity: strip.hovered < 0 || strip.hovered === index ? 1 : 0.35
                    Behavior on width { NumberAnimation { duration: 700; easing.type: Easing.OutCubic } }
                    Behavior on opacity { NumberAnimation { duration: 140 } }
                }
            }

            // What's being added, marching in.
            Rectangle {
                id: pendingBand
                height: bar.height
                width: Math.min(bar.room * (1 - strip.usedShare), bar.span(strip.pending))
                visible: strip.pending > 0
                radius: bar.corner
                clip: true
                color: theme.alpha(theme.accent, 0.22)
                Behavior on width { NumberAnimation { duration: 500; easing.type: Easing.OutCubic } }
                Row {
                    spacing: 5
                    y: -4
                    NumberAnimation on x { from: -8; to: 0; duration: 520; loops: Animation.Infinite; running: pendingBand.visible }
                    Repeater {
                        model: Math.ceil(pendingBand.width / 8) + 2
                        Rectangle { width: 3; height: 16; color: theme.alpha(theme.accent, 0.75); rotation: 30 }
                    }
                }
            }

            // Free space.
            Rectangle {
                height: bar.height
                width: Math.max(0, bar.width - x)
                radius: bar.corner
                color: theme.surface
                border.width: 1
                border.color: theme.line
            }
        }
    }

    HoverHandler {
        id: barHover
        target: bar
        onPointChanged: strip.pick(point.position.x)
        onHoveredChanged: if (!hovered) strip.hovered = -1
    }
    function pick(x) {
        if (!barHover.hovered) { hovered = -1; return }
        var at = 0
        for (var i = 0; i < usage.length; i++) {
            var w = bar.span(usage[i].bytes)
            if (w <= 0) continue
            if (x >= at - bar.gap / 2 && x < at + w + bar.gap / 2) { hovered = i; return }
            at += w + bar.gap
        }
        hovered = -1
    }

    Item {
        id: legend
        anchors.top: bar.bottom
        anchors.topMargin: 7
        width: parent.width
        implicitHeight: left.implicitHeight

        readonly property var band: strip.hovered >= 0 ? strip.usage[strip.hovered] : null

        Text {
            id: left
            width: parent.width - right.implicitWidth - 8
            elide: Text.ElideRight
            font.family: Style.font
            font.pixelSize: Style.small
            color: legend.band ? Style.kindColor(legend.band.kind) : theme.dim
            text: {
                var b = legend.band
                if (b) {
                    var name = strip.labels[b.kind] || b.kind
                    return b.count > 0 ? qsTr("%1 · %2 · %3").arg(name).arg(b.count.toLocaleString(Qt.locale(), 'f', 0)).arg(backend.formatSize(b.bytes))
                                       : qsTr("%1 · %2").arg(name).arg(backend.formatSize(b.bytes))
                }
                if (strip.pending > 0)
                    return qsTr("+%1 on the way").arg(backend.formatSize(strip.pending))
                return qsTr("%1 free").arg(backend.formatSize(strip.free))
            }
        }
        Text {
            id: right
            anchors.right: parent.right
            font.family: Style.font
            font.pixelSize: Style.small
            color: theme.faint
            text: legend.band || strip.capacity <= 0 ? "" : qsTr("of %1").arg(backend.formatSize(strip.capacity))
        }
    }
}
