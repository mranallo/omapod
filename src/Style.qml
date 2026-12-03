pragma Singleton
import QtQuick

// Sizes, type and icons shared by every part of the window. Colors are the
// theme's (the `theme` object follows Omarchy's palette live).
QtObject {
    readonly property string font: theme.fontFamily

    // A type scale like the Omarchy shell's, a notch larger for a window.
    readonly property int caption: 10
    readonly property int small: 11
    readonly property int body: 13
    readonly property int title: 15
    readonly property int heading: 22
    readonly property int display: 26

    readonly property int sidebarWidth: 296
    readonly property int rowHeight: 34
    readonly property int gutter: 20

    // Corners follow Hyprland's rounding; small things cap it.
    function radius(cap) { return Math.min(cap === undefined ? 999 : cap, theme.radius) }

    // Material Design icons from the Nerd Font Omarchy's monospace font is.
    readonly property string iconSongs: "\u{F075A}"
    readonly property string iconAlbums: "\u{F0025}"
    readonly property string iconPlaylist: "\u{F0CB8}"
    readonly property string iconAudiobooks: "\u{F02CB}"
    readonly property string iconPodcasts: "\u{F0994}"
    readonly property string iconVideos: "\u{F0567}"
    readonly property string iconSearch: "\u{F0349}"
    readonly property string iconPlus: "\u{F0415}"
    readonly property string iconEject: "\u{F01EA}"
    readonly property string iconClose: "\u{F0156}"
    readonly property string iconCheck: "\u{F012C}"
    readonly property string iconAlert: "\u{F0028}"
    readonly property string iconFolder: "\u{F024B}"
    readonly property string iconDelete: "\u{F01B4}"
    readonly property string iconPencil: "\u{F03EB}"
    readonly property string iconUsb: "\u{F0553}"
    readonly property string iconCopy: "\u{F018F}"
    readonly property string iconKeyboard: "\u{F030C}"

    // The colors for what fills an iPod, from the theme's own hues.
    function kindColor(kind) {
        var s = theme.swatches
        function pick(i) { return s.length ? s[i % s.length] : theme.accent }
        switch (kind) {
        case "music": return theme.accent
        case "audiobooks": return pick(6)
        case "podcasts": return pick(3)
        case "videos": return pick(2)
        default: return theme.faint
        }
    }
}
