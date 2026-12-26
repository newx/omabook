import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.omabook.app

// A question about the library, answered with books from it.
Item {
    id: view

    property AiLibrary librarian
    property string problem: ""
    property string saved: ""

    readonly property bool asking: view.librarian !== null && view.librarian.asking
    readonly property var picks: view.librarian ? view.librarian.picks : []

    signal bookPicked(int bookId)

    function ask() {
        view.problem = ""
        view.saved = ""
        view.librarian.ask(question.text)
    }

    ColumnLayout {
        anchors { fill: parent; margins: Theme.pad + 4 }
        spacing: Theme.pad

        RowLayout {
            Layout.fillWidth: true
            Layout.maximumWidth: 900
            spacing: Theme.gap
            Field {
                id: question
                Layout.fillWidth: true
                placeholderText: "What do I have on the history of science?"
                enabled: !view.asking
                onCommitted: view.ask()
            }
            FlatButton {
                text: view.asking ? "Stop" : "Ask"
                enabled: view.asking || question.text.trim() !== ""
                onClicked: view.asking ? view.librarian.stopAsking() : view.ask()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.maximumWidth: 900
            visible: status.text !== ""
            BusyIndicator { running: view.asking; visible: running; implicitWidth: 18; implicitHeight: 18 }
            Label {
                id: status
                Layout.fillWidth: true
                text: view.librarian && view.librarian.answer_status !== "" ? view.librarian.answer_status
                    : view.librarian && view.librarian.question === "" ? "Answers name books you have, with a reason for each."
                    : ""
                textFormat: Text.PlainText
                color: Theme.muted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }

        AnswerBox {
            Layout.fillWidth: true
            Layout.maximumWidth: 900
            visible: text !== ""
            text: view.librarian ? view.librarian.answer : ""
        }

        RowLayout {
            Layout.maximumWidth: 900
            visible: view.picks.length > 0 && !view.asking
            spacing: Theme.gap
            Field {
                id: shelfName
                Layout.preferredWidth: 260
                placeholderText: "Name of a new shelf"
                onCommitted: view.keep()
            }
            FlatButton {
                text: "Keep as a shelf"
                enabled: shelfName.text.trim() !== ""
                onClicked: view.keep()
            }
            Label {
                Layout.fillWidth: true
                text: view.problem || view.saved
                color: view.problem !== "" ? Theme.accent : Theme.muted
                font.pixelSize: 12
                elide: Text.ElideRight
            }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.maximumWidth: 900
            clip: true
            spacing: 2
            model: view.picks
            ScrollBar.vertical: ScrollBar { }

            delegate: Item {
                id: pick
                required property var modelData
                width: list.width
                height: 76

                Rectangle {
                    anchors.fill: parent
                    radius: Theme.radiusSm
                    color: hover.hovered ? Theme.surfaceHover : "transparent"
                }
                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                PressArea { onClicked: view.bookPicked(pick.modelData.id) }

                RowLayout {
                    anchors { fill: parent; margins: 6 }
                    spacing: Theme.pad
                    Rectangle {
                        Layout.preferredWidth: 45
                        Layout.preferredHeight: 64
                        color: Theme.coverPlaceholder
                        clip: true
                        Image {
                            anchors.fill: parent
                            source: pick.modelData.cover
                            sourceSize.width: 90
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            Layout.fillWidth: true
                            text: pick.modelData.title
                            textFormat: Text.PlainText
                            color: Theme.text
                            font.pixelSize: 13
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            text: pick.modelData.authors
                            textFormat: Text.PlainText
                            color: Theme.muted
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: pick.modelData.reason
                            textFormat: Text.PlainText
                            color: Theme.text
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
    }

    function keep() {
        var name = shelfName.text.trim()
        if (name === "") return
        view.problem = view.librarian.saveAsShelf(name)
        view.saved = view.problem === "" ? "Kept as “" + name + "”." : ""
    }

    Connections {
        target: view.librarian
        function onAnswerChanged() { if (!view.librarian.asking) shelfName.text = view.librarian.shelf_name }
    }
}
