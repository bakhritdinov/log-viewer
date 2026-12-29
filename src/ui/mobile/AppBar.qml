import QtQuick
import QtQuick.Controls.Basic
import LogViewer.App
import LogViewer.Ui

// Where am I: environment, namespace and app (tap to change) and refresh.
Rectangle {
    id: root

    signal environmentRequested()
    signal sourceRequested()

    // The badge, the app's name and refresh share one line; the namespace sits
    // over the name. The line's centre, from the top; with nothing connected
    // only the title is left, centred as on the other tabs.
    readonly property int lineCenter: Session.needsSetup ? height / 2 : 33
    readonly property int gutter: 12          // the screen's side margin

    implicitHeight: Theme.phoneBarHeight
    color: Theme.surface

    // The line under the bar; connected, the search block under it draws its own.
    Rectangle {
        visible: Session.needsSetup
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        height: 1
        color: Theme.border
    }

    AbstractButton {
        id: envButton
        visible: !Session.needsSetup
        x: root.gutter
        anchors.verticalCenter: parent.top
        anchors.verticalCenterOffset: root.lineCenter
        implicitHeight: 44
        implicitWidth: envBadge.implicitWidth
        Accessible.name: qsTr("Environment: %1").arg(Session.environmentName)
        onClicked: root.environmentRequested()
        contentItem: Item {
            Rectangle {
                id: envBadge
                objectName: "envBadge"
                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: envRow.implicitWidth + 16
                implicitHeight: 26
                radius: Theme.radiusMd
                color: Theme.tint(Session.environmentColor, envButton.pressed ? 0.24 : 0.14)
                border.width: 1
                border.color: Theme.tint(Session.environmentColor, 0.6)
                Row {
                    id: envRow
                    anchors.centerIn: parent
                    spacing: 6
                    Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 6; height: 6; radius: 3; color: Session.environmentColor }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: Session.environmentName
                        font.family: Theme.sans
                        font.pixelSize: Theme.fontXs
                        font.weight: Font.DemiBold
                        color: Theme.textStrong
                    }
                }
            }
        }
        background: null
    }

    // The namespace over the app's name; the whole block opens the source sheet.
    AbstractButton {
        id: sourceButton
        anchors.left: envButton.visible ? envButton.right : parent.left
        // Text starts 6 px in (the pressed background's padding): on the gutter,
        // or with nothing connected on the 16 px edge of the other tabs' titles.
        anchors.leftMargin: envButton.visible ? 4 : Session.needsSetup ? 16 - 6 : root.gutter - 6
        anchors.right: refresh.visible ? refresh.left : parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        enabled: !Session.needsSetup
        Accessible.name: qsTr("Source: %1 / %2").arg(Session.namespaceName).arg(Session.app)
        onClicked: root.sourceRequested()
        background: Rectangle { radius: Theme.radiusMd; color: sourceButton.pressed ? Theme.subtle : "transparent" }
        contentItem: Item {
            Text {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: titleRow.top
                leftPadding: 6
                visible: text !== ""
                text: Session.needsSetup ? "" : Session.namespaceName
                elide: Text.ElideRight
                font.family: Theme.mono
                font.pixelSize: Theme.fontXs
                color: Theme.textMuted
            }
            Row {
                id: titleRow
                anchors.verticalCenter: parent.top
                anchors.verticalCenterOffset: root.lineCenter
                spacing: 4
                Text {
                    objectName: "appTitle"
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, sourceButton.width - 30)
                    leftPadding: 6
                    text: Session.needsSetup ? "LogViewer" : (Session.app !== "" ? Session.app : qsTr("Choose a source"))
                    elide: Text.ElideRight
                    font.family: Theme.sans
                    font.pixelSize: Session.needsSetup ? Theme.fontXl + 2 : Theme.fontXl   // as the Chart title
                    font.weight: Font.DemiBold
                    color: Theme.textStrong
                }
                Icon { anchors.verticalCenter: parent.verticalCenter; visible: !Session.needsSetup; name: "chevronDown"; size: 14; color: Theme.textMuted }
            }
        }
    }

    // Refresh; the green dot means auto refresh is on. While loading it is
    // "Stop" (a square). Its icon ends on the gutter, like the search field.
    IconButton {
        id: refresh
        objectName: "refreshButton"
        visible: !Session.needsSetup
        anchors.right: parent.right
        anchors.rightMargin: root.gutter - (width - 20) / 2
        anchors.verticalCenter: parent.top
        anchors.verticalCenterOffset: root.lineCenter
        touch: true
        iconName: Session.loading ? "stop" : "refresh"
        label: Session.loading ? qsTr("Stop")
             : Session.autoRefreshSeconds > 0 ? qsTr("Refresh · auto refresh every %1 s").arg(Session.autoRefreshSeconds) : qsTr("Refresh")
        onClicked: Session.loading ? Session.stopLoading() : Session.search()
        Rectangle {
            visible: Session.autoRefreshSeconds > 0 && !Session.loading
            x: parent.width - 16; y: 9
            width: 8; height: 8; radius: 4
            color: Theme.success
            border.width: 2
            border.color: Theme.surface
        }
    }
}
