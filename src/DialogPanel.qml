import QtQuick

// Every dialog's panel: raised off the window in the theme's colors, with the
// corners Hyprland gives windows.
Rectangle {
    color: theme.raised
    border.width: 1
    border.color: theme.line
    radius: theme.radius
}
