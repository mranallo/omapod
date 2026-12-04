import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A context menu in the theme's colors. Its lines are ThemedMenuItems; ones
// made from Actions (and submenus' own lines) are drawn the same way, with
// icon.name as the glyph. A submenu that isn't shown leaves no line.
Menu {
    id: menu
    property bool shown: true
    Material.theme: theme.dark ? Material.Dark : Material.Light
    Material.background: theme.raised
    Material.foreground: theme.foreground
    Material.accent: theme.accent
    Material.roundedScale: theme.radius
    padding: 5
    modal: false
    dim: false

    background: Rectangle {
        implicitWidth: Style.px(268)
        color: theme.raised
        border.color: theme.line
        radius: Style.radius(8)
    }

    delegate: ThemedMenuItem {
        glyph: icon.name
        visible: !subMenu || subMenu.shown !== false
    }
}
