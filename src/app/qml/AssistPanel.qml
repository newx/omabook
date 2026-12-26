import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.omabook.app

// Summaries, explanations and questions, beside the page they are about.
Rectangle {
    id: panel

    property AiReader assistant
    property AiHighlights highlighter
    /// The mark clicked in the text, listed first.
    property int pickedMark: 0
    property string markProblem: ""
    property var can: ({})

    readonly property bool busy: panel.assistant !== null && panel.assistant.busy
    readonly property bool typing: question.activeFocus

    signal closeRequested()
    signal pageRequested()
    signal chapterRequested()
    signal asked(string question, string scope)
    signal markOpened(int id)
    signal markKept(int id)

    color: Theme.surface

    ColumnLayout {
        anchors { fill: parent; margins: Theme.pad }
        spacing: Theme.gap

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: "ASSISTANT"
                color: Theme.muted
                font.pixelSize: 10
                font.bold: true
                font.letterSpacing: 1.4
            }
            IconButton { glyph: "×"; tooltip: "Close"; onClicked: panel.closeRequested() }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: panel.can.summaries === true
            spacing: 6
            FlatButton { text: "Sum up page"; enabled: !panel.busy; onClicked: panel.pageRequested() }
            FlatButton { text: "Sum up chapter"; enabled: !panel.busy; onClicked: panel.chapterRequested() }
        }

        Label {
            Layout.fillWidth: true
            visible: panel.can.explain === true
            text: "Select a word or a passage to have it explained."
            color: Theme.muted
            wrapMode: Text.WordWrap
            font.pixelSize: 11
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: panel.can.ask_book === true
            spacing: 6

            Field {
                id: question
                Layout.fillWidth: true
                placeholderText: "Ask about the book"
                enabled: !panel.busy
                onCommitted: (value) => { if (value !== "") panel.asked(value, scope.current) }
            }
            // The one that cannot give the ending away comes first.
            ChoiceRow {
                id: scope
                current: "so_far"
                options: [{ value: "so_far", label: "What I've read" },
                          { value: "page", label: "This page" },
                          { value: "book", label: "All of it" }]
                onPicked: (value) => scope.current = value
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

        ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true

            ColumnLayout {
                width: scroll.availableWidth
                spacing: Theme.gap

                Label {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: panel.assistant ? panel.assistant.heading : ""
                    textFormat: Text.PlainText
                    color: Theme.text
                    font.pixelSize: 13
                    font.bold: true
                    wrapMode: Text.WordWrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: status.text !== ""
                    BusyIndicator { running: panel.busy; visible: running; implicitWidth: 18; implicitHeight: 18 }
                    Label {
                        id: status
                        Layout.fillWidth: true
                        text: panel.assistant ? panel.assistant.status : ""
                        textFormat: Text.PlainText
                        color: Theme.muted
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                    FlatButton { visible: panel.busy; text: "Stop"; onClicked: panel.assistant.stop() }
                }

                AnswerBox {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: panel.assistant ? panel.assistant.answer : ""
                }

                RowLayout {
                    visible: panel.assistant !== null && panel.assistant.kept
                    Label {
                        Layout.fillWidth: true
                        text: "Kept from an earlier time."
                        color: Theme.muted
                        font.pixelSize: 11
                    }
                    FlatButton { text: "Do it again"; onClicked: panel.assistant.redoChapter() }
                }

                Repeater {
                    model: panel.assistant ? panel.assistant.sources : []
                    delegate: Label {
                        required property string modelData
                        Layout.fillWidth: true
                        text: "“" + modelData + "”"
                        textFormat: Text.PlainText
                        color: Theme.muted
                        font.pixelSize: 11
                        font.italic: true
                        wrapMode: Text.WordWrap
                    }
                }

                MarkList {
                    Layout.fillWidth: true
                    visible: panel.can.highlights === true
                    highlighter: panel.highlighter
                    picked: panel.pickedMark
                    problem: panel.markProblem
                    onOpened: (id) => panel.markOpened(id)
                    onKept: (id) => { panel.markProblem = ""; panel.markKept(id) }
                }
            }
        }
    }

    Rectangle { width: 1; height: parent.height; color: Theme.border }
}
