import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.omabook.app

// Books wanted and not had yet, and the ones that have since turned up.
Item {
    id: view

    property WishlistModel wishlist
    property string problem: ""

    signal bookPicked(int bookId)

    function add() {
        if (titleField.text.trim() === "") return
        view.problem = view.wishlist.add(titleField.text, authorField.text, noteField.text)
        if (view.problem !== "") return
        titleField.text = ""
        authorField.text = ""
        noteField.text = ""
        titleField.forceActiveFocus()
    }

    ColumnLayout {
        anchors { fill: parent; margins: Theme.pad + 4 }
        spacing: Theme.pad

        RowLayout {
            Layout.fillWidth: true
            Layout.maximumWidth: 900
            spacing: Theme.gap
            Field {
                id: titleField
                Layout.fillWidth: true
                Layout.preferredWidth: 3
                placeholderText: "A book you want"
                onCommitted: view.add()
            }
            Field {
                id: authorField
                Layout.fillWidth: true
                Layout.preferredWidth: 2
                placeholderText: "Author"
                onCommitted: view.add()
            }
            Field {
                id: noteField
                Layout.fillWidth: true
                Layout.preferredWidth: 2
                placeholderText: "Note"
                onCommitted: view.add()
            }
            FlatButton {
                text: "Add"
                enabled: titleField.text.trim() !== ""
                onClicked: view.add()
            }
        }

        Label {
            visible: view.problem !== ""
            text: view.problem
            color: Theme.accent
            font.pixelSize: 12
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.maximumWidth: 900
            clip: true
            spacing: 2
            model: view.wishlist ? view.wishlist.wishes : []
            ScrollBar.vertical: ScrollBar { }

            Label {
                anchors { left: parent.left; right: parent.right }
                visible: list.count === 0
                text: "Nothing wished for. When a book you add here is imported, it is ticked off by itself."
                color: Theme.muted
                wrapMode: Text.WordWrap
                font.pixelSize: 12
            }

            delegate: Rectangle {
                id: wish
                required property var modelData
                readonly property bool here: modelData.acquired && modelData.bookId > 0
                width: list.width
                height: 48
                radius: Theme.radiusSm
                color: hover.hovered ? Theme.surfaceHover : "transparent"
                HoverHandler { id: hover; cursorShape: wish.here ? Qt.PointingHandCursor : Qt.ArrowCursor }
                PressArea {
                    enabled: wish.here
                    onClicked: view.bookPicked(wish.modelData.bookId)
                }

                RowLayout {
                    anchors { fill: parent; leftMargin: 8; rightMargin: 8 }
                    spacing: Theme.gap
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            Layout.fillWidth: true
                            text: wish.modelData.title
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: wish.modelData.acquired ? Theme.muted : Theme.text
                            font.pixelSize: 13
                        }
                        Label {
                            Layout.fillWidth: true
                            text: [wish.modelData.author, wish.modelData.note,
                                   wish.here ? "in your library" : wish.modelData.acquired ? "got it" : ""]
                                .filter((part) => part !== "").join(" · ")
                            visible: text !== ""
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: Theme.muted
                            font.pixelSize: 11
                        }
                    }
                    FlatButton {
                        text: wish.modelData.acquired ? "Still want it" : "Got it"
                        onClicked: view.wishlist.setAcquired(wish.modelData.id, !wish.modelData.acquired)
                    }
                    FlatButton {
                        text: "Remove"
                        onClicked: view.wishlist.remove(wish.modelData.id)
                    }
                }
            }
        }
    }
}
