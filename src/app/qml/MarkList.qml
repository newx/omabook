import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.omabook.app

// The passages the model picked out, up to the one on screen.
ColumnLayout {
    id: list

    property AiHighlights highlighter
    /// Listed first and outlined: the one just clicked in the text.
    property int picked: 0
    property string problem: ""

    readonly property var marks: {
        var all = list.highlighter ? list.highlighter.marks : []
        // Beyond this nobody scrolls, and each one is a delegate.
        return all.filter((m) => m.id === list.picked)
            .concat(all.filter((m) => m.id !== list.picked)).slice(0, 80)
    }
    readonly property bool busy: list.highlighter !== null && list.highlighter.busy
    readonly property int unread: list.highlighter ? list.highlighter.unread : -1

    signal opened(int id)
    signal kept(int id)

    spacing: Theme.gap

    Label {
        text: "WORTH NOTICING"
        color: Theme.muted
        font.pixelSize: 10
        font.bold: true
        font.letterSpacing: 1.4
    }

    RowLayout {
        Layout.fillWidth: true
        FlatButton {
            text: list.busy ? "Stop" : list.unread === 0 ? "Mark the book again" : "Mark the whole book"
            tooltip: list.busy ? "" : list.unread === 0 ? "Throws these marks away and sends the book again"
                : list.unread > 0 ? "Sends the " + list.unread + " parts not read yet" : "Sends the whole text, once"
            onClicked: list.busy ? list.highlighter.stop() : list.highlighter.markBook()
        }
        Label {
            Layout.fillWidth: true
            text: list.problem !== "" ? list.problem
                : list.highlighter && list.highlighter.status !== "" ? list.highlighter.status
                : list.marks.length === 0 ? "Nothing marked up to here." : ""
            textFormat: Text.PlainText
            color: Theme.muted
            font.pixelSize: 11
            wrapMode: Text.WordWrap
        }
    }

    Repeater {
        model: list.marks
        delegate: Rectangle {
            id: entry
            required property var modelData
            Layout.fillWidth: true
            implicitHeight: content.implicitHeight + 2 * Theme.gap
            radius: Theme.radiusSm
            color: hover.hovered ? Theme.surfaceHover : "transparent"
            border.width: 1
            border.color: modelData.id === list.picked ? Theme.accent : Theme.border

            HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
            PressArea { onClicked: list.opened(entry.modelData.id) }

            ColumnLayout {
                id: content
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.gap }
                spacing: 4
                Label {
                    Layout.fillWidth: true
                    text: entry.modelData.quote
                    textFormat: Text.PlainText
                    color: Theme.muted
                    font.pixelSize: 11
                    font.italic: true
                    wrapMode: Text.WordWrap
                }
                Label {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: entry.modelData.note
                    textFormat: Text.PlainText
                    color: Theme.text
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
                RowLayout {
                    FlatButton {
                        text: "Keep"
                        tooltip: "Make it one of your own highlights"
                        onClicked: list.kept(entry.modelData.id)
                    }
                    FlatButton { text: "Dismiss"; onClicked: list.highlighter.drop(entry.modelData.id) }
                }
            }
        }
    }
}
