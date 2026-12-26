import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.omabook.app

// Where the app opens: what the reading adds up to, the books being read, and
// under them the last thirty days and where the time went.
//
// One grid of books, with the rest as its header and footer, so the page
// scrolls as one and the keyboard moves through the books as it does elsewhere.
Item {
    id: view

    property ReadingStatsModel stats
    readonly property alias grid: books

    signal bookPicked(int bookId)
    signal bookOpened(int bookId)
    signal favoriteToggled(int bookId)
    signal queueToggled(int bookId)
    signal deleteRequested(int bookId, string title)
    signal keyPressed(var event)

    readonly property var figures: stats ? stats.figures : ({})
    readonly property var days: stats ? stats.days : []

    function reload() {
        reading.setFilterAndReload("reading")
        if (stats) stats.reload()
    }

    LibraryModel { id: reading }

    component Tile: Rectangle {
        property string name: ""
        property string value: ""
        // Equal shares of one row, however narrow the window.
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: 1
        implicitHeight: tile.implicitHeight + 24
        radius: Theme.radius
        color: Theme.surface
        border.width: 1
        border.color: Theme.border

        ColumnLayout {
            id: tile
            anchors { fill: parent; margins: 12 }
            spacing: 6
            Label {
                Layout.fillWidth: true
                text: parent.parent.name
                color: Theme.muted
                font.pixelSize: 10
                font.letterSpacing: 0.5
                font.capitalization: Font.AllUppercase
                // Two lines in a narrow window: cut short, "done this month"
                // and "done this year" are the same words.
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredHeight: 30
                verticalAlignment: Text.AlignBottom
                text: parent.parent.value
                color: Theme.text
                font.pixelSize: 24
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 9
                elide: Text.ElideRight
            }
        }
    }

    component Heading: Label {
        color: Theme.text
        font.pixelSize: 15
        font.bold: true
    }

    GridView {
        id: books
        anchors.fill: parent
        anchors.margins: Theme.pad + 4
        clip: true
        model: reading
        cellWidth: 196 + Theme.gridGap
        cellHeight: Math.round(196 * Theme.coverRatio) + 106 + Theme.gridGap
        activeFocusOnTab: true
        ScrollBar.vertical: ScrollBar {}
        Keys.onPressed: (event) => view.keyPressed(event)

        // The header grows upwards, so when its labels wrap a page that was at
        // the top would be left scrolled past it.
        function keepTop() { if (contentY - originY < 60) positionViewAtBeginning() }

        header: ColumnLayout {
            width: books.width
            onHeightChanged: Qt.callLater(books.keepTop)
            spacing: Theme.gap

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.gap
                Tile { name: "Last 30 days"; value: view.figures.recent || "" }
                Tile { name: "Avg per day"; value: view.figures.average || "" }
                Tile { name: "Days in a row"; value: String(view.figures.streak || 0) }
                Tile { name: "Done this month"; value: String(view.figures.finished_month || 0) }
                Tile { name: "Done this year"; value: String(view.figures.finished_year || 0) }
                Tile { name: "In all"; value: view.figures.total || "" }
            }

            Heading {
                text: "Currently reading"
                Layout.topMargin: Theme.pad
                Layout.bottomMargin: Theme.pad
            }

            Label {
                Layout.fillWidth: true
                Layout.bottomMargin: Theme.pad
                visible: reading.count === 0
                text: "Nothing yet. A book you open shows up here."
                wrapMode: Text.WordWrap
                color: Theme.muted
                font.pixelSize: 13
            }
        }

        delegate: Item {
            id: cell
            required property var model
            required property int index
            readonly property Item card: cardItem
            width: books.cellWidth - Theme.gridGap
            height: books.cellHeight - Theme.gridGap

            BookCard {
                id: cardItem
                anchors.fill: parent
                bookTitle: cell.model.title
                bookAuthor: cell.model.author
                readProgress: cell.model.progress
                bookFormat: cell.model.format
                cover: cell.model.coverUrl
                favorite: cell.model.isFavorite
                queued: cell.model.isQueued
                textQuality: cell.model.textQuality
                focused: books.activeFocus && cell.index === books.currentIndex
                onOpened: view.bookOpened(cell.model.bookId)
                onFavoriteToggled: view.favoriteToggled(cell.model.bookId)
                onQueueToggled: view.queueToggled(cell.model.bookId)
                onDeleteRequested: view.deleteRequested(cell.model.bookId, cell.model.title)
                onDetailsRequested: view.bookPicked(cell.model.bookId)
            }
        }

        footer: ColumnLayout {
            width: books.width
            spacing: Theme.pad * 2

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.gap

                Label {
                    text: "Minutes a day, last 30 days"
                    color: Theme.text
                    font.pixelSize: 13
                    font.bold: true
                }

                Item {
                    id: plot
                    Layout.fillWidth: true
                    Layout.preferredHeight: 200

                    readonly property int peakIndex: {
                        var best = -1
                        for (var i = 0; i < view.days.length; i++)
                            if (view.days[i].minutes > 0 && (best < 0 || view.days[i].minutes > view.days[best].minutes))
                                best = i
                        return best
                    }
                    // Never less than ten minutes tall, so that one minute of
                    // reading does not fill the plot.
                    readonly property real ceiling: peakIndex < 0 ? 10 : Math.max(10, view.days[peakIndex].minutes)
                    readonly property real plotHeight: height - 40
                    readonly property real slot: width / Math.max(1, view.days.length)

                    Repeater {
                        model: view.days
                        // The slot is what the pointer hits, not the bar: a
                        // two-minute day is a few pixels tall.
                        delegate: Item {
                            id: day
                            required property int index
                            required property var modelData
                            x: index * plot.slot
                            width: plot.slot
                            height: plot.height - 20

                            HoverHandler { id: hover }
                            ToolTip.visible: hover.hovered
                            ToolTip.text: day.modelData.label + ": "
                                + (day.modelData.minutes > 0 ? day.modelData.time : "none")

                            Rectangle {
                                anchors.bottom: parent.bottom
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: Math.min(24, plot.slot - 2)
                                visible: day.modelData.minutes > 0
                                height: Math.max(2, plot.plotHeight * day.modelData.minutes / plot.ceiling)
                                topLeftRadius: Math.min(4, height)
                                topRightRadius: Math.min(4, height)
                                color: hover.hovered ? Theme.text : Theme.accent

                                Label {
                                    anchors.bottom: parent.top
                                    anchors.bottomMargin: 3
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    visible: day.index === plot.peakIndex
                                    text: Math.round(day.modelData.minutes)
                                    color: Theme.text
                                    font.pixelSize: 11
                                }
                            }
                        }
                    }

                    Rectangle {
                        width: parent.width
                        height: 1
                        y: parent.height - 20
                        color: Theme.border
                    }
                    Label {
                        anchors.bottom: parent.bottom
                        text: view.days.length ? view.days[0].label : ""
                        color: Theme.muted
                        font.pixelSize: 11
                    }
                    Label {
                        anchors { bottom: parent.bottom; right: parent.right }
                        text: "today"
                        color: Theme.muted
                        font.pixelSize: 11
                    }
                    Label {
                        anchors.centerIn: parent
                        visible: plot.peakIndex < 0
                        text: "Nothing yet. Time counts while pages are being turned."
                        color: Theme.muted
                        font.pixelSize: 12
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                visible: view.stats !== null && view.stats.top_books.length > 0
                spacing: 2

                Label {
                    text: "Where the time went"
                    color: Theme.text
                    font.pixelSize: 13
                    font.bold: true
                    Layout.bottomMargin: 4
                }
                Repeater {
                    model: view.stats ? view.stats.top_books : []
                    delegate: Rectangle {
                        id: entry
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 28
                        radius: Theme.radiusSm
                        color: entryHover.hovered ? Theme.surfaceHover : "transparent"
                        HoverHandler { id: entryHover; cursorShape: Qt.PointingHandCursor }
                        PressArea { onClicked: view.bookPicked(entry.modelData.bookId) }
                        Label {
                            anchors { left: parent.left; right: time.left; verticalCenter: parent.verticalCenter; margins: 6 }
                            text: entry.modelData.title
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: Theme.text
                            font.pixelSize: 12
                        }
                        Label {
                            id: time
                            anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
                            text: entry.modelData.time
                            color: Theme.muted
                            font.pixelSize: 12
                        }
                    }
                }
            }
        }
    }
}
