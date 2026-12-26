import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.omabook.app

// What the reading adds up to: a few figures, the last thirty days, and where
// the time went.
Item {
    id: view

    property ReadingStatsModel stats

    signal bookPicked(int bookId)

    readonly property var figures: stats ? stats.figures : ({})
    readonly property var days: stats ? stats.days : []

    component Figure: ColumnLayout {
        property string name: ""
        property string value: ""
        spacing: 2
        Label { text: parent.value; color: Theme.text; font.pixelSize: 22 }
        Label { text: parent.name; color: Theme.muted; font.pixelSize: 11 }
    }

    ScrollView {
        id: scroll
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            x: Theme.pad + 4
            y: Theme.pad + 4
            width: Math.min(scroll.availableWidth - 2 * x, 900)
            spacing: Theme.pad * 2

            Flow {
                Layout.fillWidth: true
                spacing: Theme.pad * 3
                Figure { name: "read in the last 30 days"; value: view.figures.recent || "" }
                Figure { name: "on a day with reading"; value: view.figures.average || "" }
                Figure {
                    name: view.figures.streak === 1 ? "day in a row" : "days in a row"
                    value: String(view.figures.streak || 0)
                }
                Figure { name: "finished this month"; value: String(view.figures.finished_month || 0) }
                Figure { name: "finished this year"; value: String(view.figures.finished_year || 0) }
                Figure { name: "read in all"; value: view.figures.total || "" }
            }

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
