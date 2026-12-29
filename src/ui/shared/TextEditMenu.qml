import QtQuick

// Select all / Cut / Copy / Paste for a text field, on a long press: touch has
// no selection in Qt's fields. Off where the system shows its own menu
// (TextEditing). The menu takes no focus: the field keeps its keyboard and
// selection.
Item {
    id: root

    required property TextInput target
    readonly property alias menu: menu

    function openAt(x) {
        root.target.forceActiveFocus()
        menu.pressX = x
        if (menu.hasItems) menu.open()
    }

    TapHandler {
        parent: root.target
        enabled: root.enabled && !TextEditing.systemMenu
        onLongPressed: root.openAt(point.position.x)
    }

    AppMenu {
        id: menu
        objectName: "textEditMenu"
        property real pressX: 0
        parent: root.target
        focus: false
        minimumWidth: 160
        x: Math.max(0, Math.min(root.target.width - width, pressX - width / 2))
        // Under the field, or above when there is no room below.
        y: root.target.mapToItem(null, 0, root.target.height).y + height + 16 < (root.target.Window.height || 0)
           ? root.target.height + 6 : -height - 6

        // From the conditions: items of a closed menu are never visible.
        readonly property bool canSelectAll: root.target.length > 0 && root.target.selectedText.length < root.target.length
        readonly property bool canPaste: !root.target.readOnly
        readonly property bool hasItems: canSelectAll || (selected && !hidden) || canPaste

        readonly property bool hidden: root.target.echoMode !== TextInput.Normal
        readonly property bool selected: root.target.selectedText !== ""

        AppMenuItem {
            objectName: "selectAllItem"
            visible: menu.canSelectAll
            focusPolicy: Qt.NoFocus
            text: qsTr("Select all")
            onTriggered: {
                root.target.selectAll()
                Qt.callLater(menu.open)   // now with Cut and Copy
            }
        }
        AppMenuItem {
            objectName: "cutItem"
            visible: menu.selected && !menu.hidden && !root.target.readOnly
            focusPolicy: Qt.NoFocus
            text: qsTr("Cut")
            onTriggered: root.target.cut()
        }
        AppMenuItem {
            objectName: "copyItem"
            visible: menu.selected && !menu.hidden
            focusPolicy: Qt.NoFocus
            text: qsTr("Copy")
            onTriggered: root.target.copy()
        }
        AppMenuItem {
            objectName: "pasteItem"
            visible: menu.canPaste
            focusPolicy: Qt.NoFocus
            text: qsTr("Paste")
            onTriggered: root.target.paste()
        }
    }
}
