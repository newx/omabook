import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.omabook.app

// Books like the one on the page: a row of covers, and the button that has the
// library compared.
ColumnLayout {
    id: section

    property AiLibrary librarian

    readonly property var books: section.librarian ? section.librarian.similar : []
    readonly property bool compared: section.librarian !== null && section.librarian.compared
    readonly property int waiting: section.librarian ? section.librarian.uncompared : 0

    signal bookPicked(int bookId)

    spacing: Theme.gap

    Flow {
        Layout.fillWidth: true
        spacing: Theme.gap
        Repeater {
            model: section.books
            delegate: Item {
                id: entry
                required property var modelData
                width: 96
                height: 96 * Theme.coverRatio + 34

                Rectangle {
                    width: parent.width
                    height: width * Theme.coverRatio
                    radius: Theme.radiusSm
                    color: Theme.coverPlaceholder
                    border.width: hover.hovered ? 1 : 0
                    border.color: Theme.accent
                    clip: true
                    Image {
                        anchors { fill: parent; margins: 1 }
                        source: entry.modelData.cover
                        sourceSize.width: 192
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                }
                Label {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: 30
                    text: entry.modelData.title
                    textFormat: Text.PlainText
                    color: Theme.text
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                PressArea { onClicked: section.bookPicked(entry.modelData.id) }
                ToolTip.visible: hover.hovered
                ToolTip.delay: 400
                ToolTip.text: entry.modelData.title + "\n" + entry.modelData.authors
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        visible: note.text !== ""
        spacing: Theme.gap
        FlatButton {
            visible: section.librarian !== null && (section.waiting > 0 || section.librarian.comparing)
            text: section.librarian && section.librarian.comparing ? "Stop" : "Compare books"
            tooltip: "Sends their titles, authors, tags and descriptions to the similarity model"
            onClicked: section.librarian.comparing ? section.librarian.stopComparing()
                                                   : section.librarian.compareBooks()
        }
        Label {
            id: note
            Layout.fillWidth: true
            text: section.librarian && section.librarian.similar_status !== "" ? section.librarian.similar_status
                : section.waiting > 0 && section.compared ? section.waiting + (section.waiting === 1
                    ? " book is new or changed since the last comparison." : " books are new or changed since the last comparison.")
                : section.waiting > 0 ? (section.books.length > 0 ? "These share a tag or the category. " : "")
                    + "Compare the books to go by what they are about."
                : section.books.length === 0 ? "Nothing like it here." : ""
            color: Theme.muted
            font.pixelSize: 11
            wrapMode: Text.WordWrap
        }
    }
}
