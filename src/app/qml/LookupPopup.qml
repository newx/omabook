import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.omabook.app

// What the online catalogues have for one book, and what to take from it.
Popup {
    id: lookup

    property OnlineMetadata online

    modal: true
    focus: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(parent ? parent.width - 80 : 640, 640)
    height: Math.min(parent ? parent.height - 80 : 560, 560)
    padding: Theme.pad
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    background: Rectangle {
        color: Theme.background
        border.width: 1
        border.color: Theme.border
        radius: Theme.radius
    }

    function show(bookId) {
        open()
        lookup.online.search(bookId)
    }

    Connections {
        target: lookup.online
        // Stays open when there is something to say about how it went.
        function onApplied() { if (lookup.online.status_line === "") lookup.close() }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        RowLayout {
            Label {
                Layout.fillWidth: true
                text: "Find this book online"
                color: Theme.text
                font.pixelSize: 14
                font.bold: true
            }
            FlatButton { text: "Close"; onClicked: lookup.close() }
        }

        Label {
            Layout.fillWidth: true
            visible: text !== ""
            text: lookup.online ? lookup.online.status_line : ""
            color: Theme.muted
            wrapMode: Text.WordWrap
            font.pixelSize: 12
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: Theme.gap
            model: lookup.online ? lookup.online.results : []
            ScrollBar.vertical: ScrollBar { }

            delegate: RowLayout {
                id: match
                required property int index
                required property var modelData
                width: list.width - 14
                spacing: Theme.pad

                Rectangle {
                    Layout.preferredWidth: 60
                    Layout.preferredHeight: 90
                    Layout.alignment: Qt.AlignTop
                    color: Theme.coverPlaceholder
                    Image {
                        anchors.fill: parent
                        source: match.modelData.thumbnail
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Label {
                        Layout.fillWidth: true
                        text: match.modelData.title
                        textFormat: Text.PlainText
                        color: Theme.text
                        font.bold: true
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                    }
                    Label {
                        Layout.fillWidth: true
                        text: [match.modelData.authors, match.modelData.published, match.modelData.publisher,
                               match.modelData.source].filter((part) => part !== "").join(" · ")
                        textFormat: Text.PlainText
                        color: Theme.muted
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }
                    Row {
                        spacing: 6
                        enabled: lookup.online && !lookup.online.busy
                        FlatButton {
                            text: "Fill in blanks"
                            tooltip: "Keeps everything you already have."
                            onClicked: lookup.online.apply(match.index, "blanks")
                        }
                        FlatButton {
                            text: "Replace all"
                            tooltip: "Overwrites title, authors, description and cover."
                            onClicked: lookup.online.apply(match.index, "everything")
                        }
                        FlatButton {
                            visible: String(match.modelData.thumbnail) !== ""
                            text: "Cover only"
                            onClicked: lookup.online.apply(match.index, "cover")
                        }
                    }
                }
            }
        }
    }
}
