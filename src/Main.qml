import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// The window: the iPod in a panel on the left, what's on it on the right, and
// one click wheel that flies between the empty window, the panel and the drop
// target, as the World Clock's globe sits in its title.
ApplicationWindow {
    id: window
    width: 1180
    height: 760
    minimumWidth: 860
    minimumHeight: 560
    visible: true
    title: ready ? qsTr("%1 · omapod").arg(backend.ipodName) : "omapod"
    color: theme.background

    Material.theme: theme.dark ? Material.Dark : Material.Light
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground
    Material.roundedScale: theme.radius

    readonly property bool ready: backend.state === "ready"
    readonly property bool overlayOpen: confirm.visible || help.shown || songMenu.visible || playlistMenu.visible
    // Letters type into a text field rather than act, and Delete deletes text.
    readonly property bool typing: activeFocusItem !== null && activeFocusItem.cursorPosition !== undefined
    readonly property bool keysFree: ready && !overlayOpen && !typing
    property bool quitting: false
    property string shownView: ""

    // Every view shows as covers or as a list, each remembering which: the
    // albums start as covers, the rest as lists.
    Settings {
        id: prefs
        location: StandardPaths.writableLocation(StandardPaths.ConfigLocation) + "/omapod.conf"
        category: "Window"
        property string gridViews: "albums"
    }
    readonly property bool albumsShown: backend.view === "albums"
    readonly property bool grid: (prefs.gridViews === "" ? [] : prefs.gridViews.split(",")).indexOf(backend.view) >= 0
    function setGrid(on) {
        var views = prefs.gridViews === "" ? [] : prefs.gridViews.split(",")
        var at = views.indexOf(backend.view)
        if (on && at < 0) views.push(backend.view)
        else if (!on && at >= 0) views.splice(at, 1)
        else return
        prefs.gridViews = views.join(",")
        Qt.callLater(window.focusList)
    }

    function focusList() {
        if (albumsShown) (grid ? albums : albumList).forceActiveFocus()
        else (grid ? songGrid : songTable).forceActiveFocus()
    }

    function requestQuit() {
        if (!backend.anyAdding) { quitting = true; Qt.quit(); return }
        confirm.ask(qsTr("Quit while adding?"),
                    backend.ipods.count > 1
                        ? qsTr("%1 of %2 songs are on the iPods. The rest won't be added; what's there is kept.").arg(backend.allAddDone).arg(backend.allAddTotal)
                        : qsTr("%1 of %2 songs are on the iPod. The rest won't be added; what's there is kept.").arg(backend.allAddDone).arg(backend.allAddTotal),
                    [{ text: qsTr("Keep adding"), mnemonic: "K" }, { text: qsTr("Quit"), mnemonic: "Q", primary: true }], 1,
                    function(index) { if (index === 1) { quitting = true; Qt.quit() } })
    }
    function requestEject() {
        if (!ready) return
        requestEjectIpod(backend.currentMount, backend.ipodName, backend.adding, backend.addDone)
    }
    // Any plugged-in iPod, from the sidebar's list as well as the shown one.
    function requestEjectIpod(mount, name, adding, done) {
        if (!adding) { backend.ejectIpod(mount); return }
        confirm.ask(backend.ipods.count > 1 ? qsTr("Eject %1 while adding?").arg(name) : qsTr("Eject while adding?"),
                    qsTr("Adding stops; the %1 songs already on the iPod stay.").arg(done),
                    [{ text: qsTr("Keep adding"), mnemonic: "K" }, { text: qsTr("Eject"), mnemonic: "E", primary: true }], 1,
                    function(index) { if (index === 1) backend.ejectIpod(mount) })
    }
    function requestRemove(ids) {
        if (!ids.length || !backend.writable) return
        confirm.ask(ids.length === 1 ? qsTr("Delete this song from the iPod?") : qsTr("Delete %n songs from the iPod?", "", ids.length),
                    qsTr("They're taken off the iPod and out of every playlist. This can't be undone."),
                    [{ text: qsTr("Cancel"), mnemonic: "C" }, { text: qsTr("Delete"), mnemonic: "D", primary: true, destructive: true }], 0,
                    function(index) { if (index === 1) backend.removeFromIpod(ids) })
    }
    function deleteKey(fromIpod) {
        var rows = backend.songs.selectedRows()
        if (!rows.length) return
        if (backend.view === "playlist" && !fromIpod)
            backend.removeFromPlaylist(backend.viewId, rows)
        else
            requestRemove(backend.songs.selectedIds())
    }

    onClosing: function(close) {
        if (backend.anyAdding && !quitting) {
            close.accepted = false
            requestQuit()
        }
    }

    Connections {
        target: backend
        function onToast(message) { toast.show(message) }
        function onStateChanged() {
            if (backend.state === "ready") {
                flyer.spinIn(2)
                Qt.callLater(window.focusList)
            }
        }
        // Focus follows going to another view, not a refresh of this one:
        // every keystroke in the search refreshes the view, and taking the
        // focus then would turn the rest of the query into shortcuts.
        function onViewChanged() {
            var shown = backend.view + "/" + backend.viewId
            if (shown === window.shownView)
                return
            window.shownView = shown
            Qt.callLater(window.focusList)
        }
    }

    Item {
        id: root
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        Sidebar {
            id: sidebar
            width: Style.sidebarWidth
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.leftMargin: window.ready ? 0 : -width - 1
            Behavior on anchors.leftMargin { NumberAnimation { duration: 480; easing.type: Easing.OutCubic } }
            onEjectRequested: window.requestEject()
            onEjectIpodRequested: function(mount, name, adding, done) { window.requestEjectIpod(mount, name, adding, done) }
            onPlaylistMenuRequested: function(id, row, x, y) { playlistMenu.openFor(id, row, x, y) }
        }

        Item {
            id: content
            anchors.left: sidebar.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            enabled: window.ready
            opacity: window.ready ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 360 } }

            ContentHeader {
                id: header
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.topMargin: 22
                anchors.leftMargin: 28
                anchors.rightMargin: 24
                grid: window.grid
                onRenameRequested: sidebar.renamePlaylist(backend.viewId)
                onSearchLeft: window.focusList()
                onLayoutPicked: function(grid) { window.setGrid(grid) }
            }

            SongTable {
                id: songTable
                visible: !window.albumsShown && !window.grid
                anchors.top: header.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.topMargin: 16
                anchors.leftMargin: 20
                anchors.rightMargin: 16
                ghost: ghost
                focus: true
                onMenuRequested: function(row, x, y) { songMenu.openFor(row, x, y) }
            }

            SongGrid {
                id: songGrid
                visible: !window.albumsShown && window.grid
                anchors.top: header.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.topMargin: 16
                anchors.leftMargin: 18
                anchors.rightMargin: 16
                ghost: ghost
                onMenuRequested: function(row, x, y) { songMenu.openFor(row, x, y) }
            }

            AlbumList {
                id: albumList
                visible: window.albumsShown && !window.grid
                anchors.top: header.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.topMargin: 16
                anchors.leftMargin: 20
                anchors.rightMargin: 16
                ghost: ghost
            }

            AlbumGrid {
                id: albums
                visible: window.albumsShown && window.grid
                anchors.top: header.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.topMargin: 16
                anchors.leftMargin: 18
                anchors.rightMargin: 16
                ghost: ghost
            }

            ViewEmpty {
                anchors.fill: songTable
                visible: backend.view !== "albums" && backend.songs.count === 0
                         || backend.view === "albums" && backend.albums.count === 0 && backend.query === ""
            }
        }

        DropOverlay {
            id: dropOverlay
            anchors.fill: content
            accepting: window.ready && backend.writable && !window.overlayOpen
        }

        EmptyState {
            id: empty
            anchors.fill: parent
            opacity: window.ready ? 0 : 1
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 300 } }
        }

        // The one wheel. It sits in whichever slot fits what's happening, and
        // flies to the next one when that changes.
        ClickWheel {
            id: flyer
            z: 50
            readonly property Item slot: dropOverlay.active ? dropOverlay.wheelSlot
                                       : window.ready ? sidebar.wheelSlot : empty.wheelSlot
            readonly property bool home: slot === sidebar.wheelSlot
            property real t: 1
            property rect from

            interactive: home || slot === empty.wheelSlot
            busy: backend.adding || backend.saving && home || backend.state === "opening"
                  || backend.state === "ejecting" || backend.mounting !== ""
            progress: backend.adding ? backend.addDone / Math.max(1, backend.addTotal)
                    : backend.state === "ejected" ? 1 : -1
            glow: backend.state === "failed" ? theme.urgent : theme.accent

            function slotRect() {
                var p = slot.mapToItem(root, 0, 0)
                return Qt.rect(p.x, p.y, slot.width, slot.height)
            }
            function follow() {
                var r = slotRect()
                var k = t >= 1 ? 1 : flight.easing.valueForProgress(t)
                x = from.x + (r.x - from.x) * k
                y = from.y + (r.y - from.y) * k
                width = from.width + (r.width - from.width) * k
                height = width
            }
            onSlotChanged: {
                from = Qt.rect(x, y, width, height)
                t = 0
                flight.restart()
            }
            onTChanged: follow()
            NumberAnimation {
                id: flight
                target: flyer; property: "t"
                from: 0; to: 1
                duration: 720
                easing.type: Easing.InOutCubic
            }
            Component.onCompleted: { var r = slotRect(); from = r; follow() }

            onClicked: {
                if (home && backend.writable && !backend.adding) backend.addMusic()
                else if (!window.ready) spinIn(1)
            }

            // What the hub says: how far adding has got, or what to do.
            Text {
                anchors.centerIn: parent
                readonly property bool percent: backend.adding && flyer.width >= 56
                text: percent ? Math.round(flyer.progress * 100)
                    : backend.state === "failed" || backend.problem !== "" && !window.ready ? Style.iconAlert
                    : backend.state === "ejected" ? Style.iconCheck
                    : flyer.slot === dropOverlay.wheelSlot ? Style.iconPlus
                    : flyer.home ? (flyer.hovered && backend.writable ? Style.iconPlus : "")
                    : Style.iconUsb
                color: flyer.slot === dropOverlay.wheelSlot || flyer.home ? theme.accent
                     : backend.state === "failed" ? theme.urgent : theme.dim
                font.family: Style.font
                font.pixelSize: percent ? Math.max(9, Math.round(flyer.width * 0.11)) : Math.max(10, Math.round(flyer.width * 0.2))
                font.weight: Font.DemiBold
            }
        }
        Connections {
            target: window
            function onWidthChanged() { if (flyer.t >= 1) flyer.follow() }
            function onHeightChanged() { if (flyer.t >= 1) flyer.follow() }
        }
        // The text size moves the wheel's slot once the sidebar has laid out
        // again at it.
        Connections {
            target: theme
            function onTextScaleChanged() { refollow.restart() }
        }
        Timer { id: refollow; interval: 60; onTriggered: if (flyer.t >= 1) flyer.follow() }

        Toast {
            id: toast
            anchors.horizontalCenter: content.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 22
            z: 60
        }

        DragGhost { id: ghost }

        SongMenu {
            id: songMenu
            onNewPlaylistRequested: function(ids) { sidebar.newPlaylist(ids) }
            onRemoveRequested: function(ids) { window.requestRemove(ids) }
        }
        PlaylistMenu {
            id: playlistMenu
            onRenameRequested: function(id) { sidebar.renamePlaylist(id) }
        }

        HelpOverlay { id: help; z: 80 }
        ConfirmDialog { id: confirm; z: 90 }
    }

    // Keys. Single letters stand down while a text field has focus, and all
    // of them while a dialog is up, so its own letters can answer it.
    Shortcut { sequences: ["Space", "A"]; context: Qt.ApplicationShortcut; enabled: window.keysFree; onActivated: backend.addMusic() }
    Shortcut { sequence: "Shift+A"; context: Qt.ApplicationShortcut; enabled: window.keysFree; onActivated: backend.addFolder() }
    Shortcut {
        sequences: ["/", StandardKey.Find]
        context: Qt.ApplicationShortcut
        enabled: window.ready && !window.overlayOpen && !(window.typing && header.search.activeFocus)
        onActivated: { header.search.forceActiveFocus(); header.search.selectAll() }
    }
    Shortcut { sequence: "N"; context: Qt.ApplicationShortcut; enabled: window.keysFree && backend.writable && backend.playlistsSupported; onActivated: sidebar.newPlaylist(backend.songs.selectedIds()) }
    Shortcut { sequence: "Delete"; context: Qt.ApplicationShortcut; enabled: window.keysFree; onActivated: window.deleteKey(false) }
    Shortcut { sequence: "Shift+Delete"; context: Qt.ApplicationShortcut; enabled: window.keysFree; onActivated: window.deleteKey(true) }
    Shortcut { sequence: StandardKey.SelectAll; context: Qt.ApplicationShortcut; enabled: window.keysFree; onActivated: backend.songs.selectAll() }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; enabled: window.keysFree && backend.canUndo; onActivated: backend.undo() }
    Shortcut { sequences: [StandardKey.Redo, "Ctrl+Shift+Z"]; context: Qt.ApplicationShortcut; enabled: window.keysFree && backend.canRedo; onActivated: backend.redo() }
    Shortcut { sequence: "1"; context: Qt.ApplicationShortcut; enabled: window.keysFree; onActivated: backend.showView("songs") }
    Shortcut { sequence: "2"; context: Qt.ApplicationShortcut; enabled: window.keysFree; onActivated: backend.showView("albums") }
    Shortcut { sequences: ["Backspace", "Alt+Left"]; context: Qt.ApplicationShortcut; enabled: window.keysFree && backend.view === "album"; onActivated: backend.showView("albums") }
    Shortcut { sequence: "E"; context: Qt.ApplicationShortcut; enabled: window.keysFree; onActivated: window.requestEject() }
    Shortcut { sequence: "V"; context: Qt.ApplicationShortcut; enabled: window.keysFree; onActivated: window.setGrid(!window.grid) }
    // With more than one iPod plugged in, step through them.
    Shortcut { sequence: "Ctrl+Tab"; context: Qt.ApplicationShortcut; enabled: !window.overlayOpen && backend.ipods.count > 1; onActivated: backend.nextIpod(1) }
    Shortcut { sequences: ["Ctrl+Shift+Tab", "Ctrl+Backtab"]; context: Qt.ApplicationShortcut; enabled: !window.overlayOpen && backend.ipods.count > 1; onActivated: backend.nextIpod(-1) }
    Shortcut {
        sequence: "F2"
        context: Qt.ApplicationShortcut
        enabled: window.keysFree && backend.writable && backend.playlistsSupported
        onActivated: if (backend.view === "playlist") sidebar.renamePlaylist(backend.viewId)
    }
    Shortcut {
        sequence: "Q"
        context: Qt.ApplicationShortcut
        enabled: !window.overlayOpen && !window.typing
        onActivated: window.requestQuit()
    }
    Shortcut {
        // Some keyboards report Shift with the question mark.
        sequences: ["?", "Shift+?"]
        context: Qt.ApplicationShortcut
        enabled: !confirm.visible && !window.typing
        onActivated: help.shown = !help.shown
    }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (confirm.visible) confirm.close(-1)
            else if (songMenu.visible) songMenu.close()
            else if (playlistMenu.visible) playlistMenu.close()
            else if (help.shown) help.shown = false
            else if (header.search.activeFocus) {
                if (header.search.text.length) header.search.clear()
                else window.focusList()
            } else if (window.typing) window.focusList()
            else if (backend.query !== "") backend.query = ""
            else if (backend.adding) backend.cancelAdding()
            else if (backend.view === "album") backend.showView("albums")
            else backend.songs.clearSelection()
        }
    }
}
