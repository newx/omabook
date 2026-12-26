import QtQuick
import QtQuick.Controls
import com.omabook.app

// The book's table of contents, beside the page.
Item {
    id: panel

    /// [{label, href, depth}], already flattened by the page: a ListView wants
    /// rows, and the nesting only ever shows up as an indent.
    property string entriesJson: "[]"
    property string currentHref: ""

    signal picked(string href)

    readonly property var entries: {
        try {
            var list = JSON.parse(panel.entriesJson || "[]")
            return Array.isArray(list) ? list : []
        } catch (e) {
            console.warn("contents: could not parse the table of contents:", e)
            return []
        }
    }

    // The section being read stays in view as pages turn, so opening the panel
    // halfway through a long book does not start at its title page.
    function reveal() {
        for (var i = 0; i < entries.length; i++) {
            if (entries[i].href === panel.currentHref) {
                list.positionViewAtIndex(i, ListView.Center)
                return
            }
        }
    }
    onCurrentHrefChanged: if (visible) reveal()
    onVisibleChanged: if (visible) Qt.callLater(reveal)

    Rectangle { anchors.fill: parent; color: Theme.surface }

    Label {
        id: heading
        anchors { left: parent.left; top: parent.top; leftMargin: Theme.pad; topMargin: Theme.pad }
        text: "CONTENTS"
        color: Theme.muted
        font.pixelSize: 10
        font.bold: true
        font.letterSpacing: 1.4
    }

    Label {
        anchors { left: parent.left; right: parent.right; top: heading.bottom; margins: Theme.pad }
        visible: panel.entries.length === 0
        text: "This book has no table of contents."
        color: Theme.muted
        font.pixelSize: 12
        wrapMode: Text.WordWrap
    }

    ListView {
        id: list
        anchors { fill: parent; topMargin: 36; bottomMargin: Theme.gap; rightMargin: 1 }
        clip: true
        model: panel.entries
        ScrollBar.vertical: ScrollBar {}

        delegate: Item {
            id: row
            required property var modelData
            readonly property bool here: modelData.href !== "" && modelData.href === panel.currentHref

            width: ListView.view.width
            height: label.implicitHeight + 12

            Rectangle {
                anchors { fill: parent; leftMargin: 6; rightMargin: 6 }
                radius: Theme.radiusSm
                color: row.here ? Theme.selected : hover.hovered ? Theme.surfaceHover : "transparent"
            }
            HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: if (row.modelData.href !== "") panel.picked(row.modelData.href) }

            Label {
                id: label
                anchors {
                    left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter
                    // Capped: a deeply nested textbook would otherwise indent
                    // its titles off the panel.
                    leftMargin: Theme.pad + Math.min(row.modelData.depth, 4) * 14
                    rightMargin: Theme.pad
                }
                text: row.modelData.label
                color: Theme.text
                opacity: row.here ? 1 : 0.85
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                font.pixelSize: 12
            }
        }
    }

    Rectangle {
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        width: 1
        color: Theme.border
    }
}
