import QtQuick
import QtQuick.Controls.Basic
import LogViewer.App
import LogViewer.Ui

// One entry of the feed: level stripe, time, level, service, how long ago,
// the message (search words emphasised, a few lines) and chosen fields under
// it. Density, tint, level and service follow the preferences.
AbstractButton {
    id: root

    required property int index
    required property string timeText
    required property string level
    required property string message
    required property real timeMs
    property var highlightTerms: []
    property real nowMs: Date.now()
    property int lines: 3
    // Came with the last refresh: a green glow that fades.
    property bool fresh: false
    // The entry a focus is around (blue frame), and the service (trace: entries
    // of several services, so it is always shown).
    property bool anchor: false
    property string service
    // The chosen fields under the message, one StyledText line (LogListModel::fieldsLine).
    property string fieldsLine
    // Vertical padding from the density.
    readonly property int pad: Session.prefs.density === "compact" ? 6 : Session.prefs.density === "comfortable" ? 14 : 10
    readonly property bool tinted: Session.prefs.tintRows && (level === "ERROR" || level === "WARN")

    // "12 s", "4 min", "2 h", "3 d" since the entry.
    readonly property string ago: {
        const s = Math.max(0, Math.round((nowMs - timeMs) / 1000))
        if (s < 60) return qsTr("%1 s").arg(s)
        if (s < 3600) return qsTr("%1 min").arg(Math.floor(s / 60))
        if (s < 86400) return qsTr("%1 h").arg(Math.floor(s / 3600))
        return qsTr("%1 d").arg(Math.floor(s / 86400))
    }

    // Positioned by hand, no layouts: cards are created and reused while the
    // feed scrolls, and on the phone (the browser, one thread) every one counts.
    implicitHeight: body.implicitHeight + 4 * pad
    focusPolicy: Qt.NoFocus
    Accessible.role: Accessible.ListItem
    Accessible.name: qsTr("%1 %2 %3").arg(timeText).arg(level).arg(message)

    // A reused card takes another entry's colours at once, not in a 400 ms fade.
    property bool fade: true
    ListView.onReused: { fade = false; Qt.callLater(() => { fade = true }) }

    background: Rectangle {
        radius: Theme.radiusLg
        color: root.pressed ? Theme.subtle : root.fresh ? Theme.successSoft : root.anchor ? Theme.accentSoft
             : root.tinted ? Theme.levelSoft(root.level) : Theme.surface
        border.width: root.anchor ? 2 : 1
        border.color: root.anchor ? Theme.accent : root.fresh ? Theme.tint(Theme.success, 0.5) : Theme.borderMuted
        Behavior on color { enabled: root.fade; ColorAnimation { duration: 400 } }
        scale: root.pressed ? 0.98 : 1
        Behavior on scale { enabled: root.fade; NumberAnimation { duration: 80 } }
    }

    contentItem: Item {
        // The level stripe.
        Rectangle {
            x: 10
            y: root.pad
            width: 3
            height: parent.height - 2 * root.pad
            radius: 2
            color: root.level !== "" ? Theme.levelColor(root.level) : Theme.border
        }
        Column {
            id: body
            x: 23
            y: 2 * root.pad
            width: parent.width - x - 12
            spacing: 4
            // Time, level, service … how long ago.
            Item {
                width: parent.width
                height: timeLabel.implicitHeight
                Text {
                    id: timeLabel
                    text: root.timeText
                    font.family: Theme.mono
                    font.pixelSize: Theme.fontSm
                    color: Theme.textMuted
                }
                Text {
                    id: levelLabel
                    x: timeLabel.width + 8
                    visible: root.level !== "" && Session.prefs.showLevel
                    text: root.level
                    font.family: Theme.sans
                    font.pixelSize: Theme.fontSm
                    font.weight: Font.DemiBold
                    color: Theme.levelTextColor(root.level)
                }
                Text {
                    x: (levelLabel.visible ? levelLabel.x + levelLabel.width : timeLabel.width) + 8
                    width: Math.max(0, agoLabel.x - 8 - x)
                    visible: root.service !== ""
                    text: root.service
                    elide: Text.ElideRight
                    font.family: Theme.mono
                    font.pixelSize: Theme.fontSm
                    color: Theme.accentText
                }
                Text {
                    id: agoLabel
                    x: parent.width - width
                    text: root.ago
                    font.family: Theme.mono
                    font.pixelSize: Theme.fontSm
                    color: Theme.textMuted
                }
            }
            Text {
                width: parent.width
                textFormat: root.highlightTerms.length > 0 ? Text.StyledText : Text.PlainText
                text: root.highlightTerms.length > 0 ? Session.highlight(root.message, root.highlightTerms, Theme.warnText) : root.message
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere   // words stay whole unless one is too long
                maximumLineCount: root.lines
                elide: Text.ElideRight
                lineHeight: 1.3
                font.family: Theme.mono
                font.pixelSize: Session.prefs.logFontSize
                color: Theme.textStrong
            }
            Text {
                width: parent.width
                visible: text !== ""
                textFormat: Text.StyledText
                text: root.fieldsLine
                elide: Text.ElideRight
                maximumLineCount: 1
                font.family: Theme.mono
                font.pixelSize: Theme.fontSm
                color: Theme.text
            }
        }
    }
}
