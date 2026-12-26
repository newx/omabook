import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.omabook.app

// One book's page: what it is, where it is filed, and what can be done to it.
FocusScope {
    id: page

    property BookDetailsModel details
    property OnlineMetadata online
    property AiSettings ai
    property AiLibrary librarian
    readonly property var can: ai ? ai.can : ({})
    readonly property var book: details ? details.book : ({})
    readonly property bool loaded: details !== null && details.book_id > 0
    property bool editing: false

    signal closeRequested()
    signal bookPicked(int bookId)
    signal readRequested(int bookId)
    signal favoriteToggled(int bookId)
    signal queueToggled(int bookId)
    signal deleteRequested(int bookId, string title)
    signal filterPicked(string filter)

    Keys.onEscapePressed: {
        if (page.editing) page.editing = false
        else page.closeRequested()
    }

    function beginEditing() {
        var values = page.book
        for (var i = 0; i < fields.count; i++) {
            var item = fields.itemAt(i)
            item.value = String(values[item.modelData.key] || "")
        }
        descriptionField.text = values.description || ""
        page.editing = true
    }

    function save() {
        var out = { description: descriptionField.text }
        for (var i = 0; i < fields.count; i++) {
            var item = fields.itemAt(i)
            out[item.modelData.key] = item.value
        }
        if (page.details.save(out)) page.editing = false
    }

    readonly property var statusNames: ({
        unread: "Unread", reading: "Reading", finished: "Finished", abandoned: "Set aside"
    })

    // Only what is known: a row of dashes says nothing.
    readonly property var facts: {
        var b = page.book
        if (!b.title) return []
        var out = []
        function add(name, value) { if (value) out.push({ name: name, value: String(value) }) }
        add("Series", b.series ? b.series + (b.series_index ? " #" + b.series_index : "") : "")
        add("Publisher", b.publisher)
        add("Published", b.published)
        add("Language", b.language)
        add("ISBN", b.isbn)
        add("Pages", b.pages > 0 ? b.pages : "")
        add("Format", b.format.toUpperCase() + (b.size > 0 ? ", " + (b.size / 1048576).toFixed(1) + " MB" : ""))
        add("Added", b.added)
        add("Started", b.started)
        add("Finished", b.completed)
        add("File", b.path)
        return out
    }

    LookupPopup { id: lookup; online: page.online }

    component Heading: Label {
        color: Theme.muted
        font.pixelSize: 10
        font.bold: true
        font.letterSpacing: 1.4
        Layout.topMargin: Theme.gap
    }

    ScrollView {
        id: scroll
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        Item {
            width: scroll.availableWidth
            implicitHeight: body.implicitHeight + 2 * body.y

            RowLayout {
                id: body
                x: Theme.pad + 4
                y: Theme.pad + 4
                width: Math.min(parent.width - 2 * x, 980)
                spacing: Theme.pad * 2

                ColumnLayout {
                    Layout.alignment: Qt.AlignTop
                    Layout.preferredWidth: 210
                    Layout.maximumWidth: 210
                    spacing: Theme.gap

                    FlatButton { text: "← Back"; onClicked: page.closeRequested() }

                    Rectangle {
                        Layout.preferredWidth: 210
                        Layout.preferredHeight: Math.round(210 * Theme.coverRatio)
                        radius: Theme.radius
                        color: Theme.coverPlaceholder
                        clip: true
                        Image {
                            anchors.fill: parent
                            source: page.book.cover || ""
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                        }
                        Label {
                            anchors { fill: parent; margins: Theme.pad }
                            visible: !page.book.cover
                            text: page.book.title || ""
                            color: Theme.muted
                            wrapMode: Text.WordWrap
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                    FlatButton {
                        Layout.fillWidth: true
                        text: page.book.progress > 0 ? "Continue reading" : "Read"
                        enabled: page.book.file_exists === true
                        onClicked: page.readRequested(page.details.book_id)
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: page.loaded && page.book.file_exists === false
                        text: "The file is missing. It was at the path shown here when it was imported."
                        color: Theme.muted
                        wrapMode: Text.WordWrap
                        font.pixelSize: 11
                    }
                    FlatButton {
                        Layout.fillWidth: true
                        text: page.book.queued ? "Remove from queue" : "Add to reading queue"
                        onClicked: page.queueToggled(page.details.book_id)
                    }
                    FlatButton {
                        Layout.fillWidth: true
                        text: page.book.favorite ? "Remove from favorites" : "Add to favorites"
                        onClicked: page.favoriteToggled(page.details.book_id)
                    }
                    FlatButton {
                        Layout.fillWidth: true
                        text: page.book.archived ? "Bring back from archive" : "Archive"
                        tooltip: page.book.archived ? "" : "Hide it everywhere except Archived. Nothing is lost."
                        onClicked: page.details.setArchived(!page.book.archived)
                    }
                    FlatButton {
                        Layout.fillWidth: true
                        text: "Remove from library…"
                        onClicked: page.deleteRequested(page.details.book_id, page.book.title)
                    }
                }

                ColumnLayout {
                    id: main
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: Theme.gap

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.gap
                        Label {
                            Layout.fillWidth: true
                            text: page.book.title || ""
                            color: Theme.text
                            font.pixelSize: 22
                            font.bold: true
                            wrapMode: Text.WordWrap
                        }
                        FlatButton {
                            Layout.alignment: Qt.AlignTop
                            visible: !page.editing && page.online !== null && page.online.enabled
                            enabled: visible && !page.online.filling
                            text: "Find online…"
                            onClicked: lookup.show(page.details.book_id)
                        }
                        FlatButton {
                            Layout.alignment: Qt.AlignTop
                            visible: !page.editing
                            text: "Edit"
                            onClicked: page.beginEditing()
                        }
                        FlatButton {
                            Layout.alignment: Qt.AlignTop
                            visible: page.editing
                            text: "Cancel"
                            onClicked: page.editing = false
                        }
                        FlatButton {
                            Layout.alignment: Qt.AlignTop
                            visible: page.editing
                            text: "Save"
                            onClicked: page.save()
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: !page.editing
                        text: page.book.authors || "Unknown author"
                        color: Theme.muted
                        font.pixelSize: 14
                        wrapMode: Text.WordWrap
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: page.details !== null && page.details.error !== ""
                        text: page.details ? page.details.error : ""
                        color: Theme.accent
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    ChoiceRow {
                        visible: !page.editing
                        options: ["unread", "reading", "finished", "abandoned"].map(
                            (s) => ({ value: s, label: page.statusNames[s] }))
                        current: page.book.status
                        onPicked: (value) => page.details.setStatus(value)
                    }

                    Row {
                        visible: !page.editing
                        spacing: 2
                        Repeater {
                            model: 5
                            delegate: Label {
                                id: star
                                required property int index
                                readonly property bool on: index < (page.book.rating || 0)
                                text: on ? "★" : "☆"
                                color: on ? Theme.accent : Theme.muted
                                font.pixelSize: 18
                                HoverHandler { id: starHover; cursorShape: Qt.PointingHandCursor }
                                // The current rating again takes it off.
                                PressArea {
                                    onClicked: page.details.setRating(
                                        page.book.rating === star.index + 1 ? 0 : star.index + 1)
                                }
                                ToolTip.visible: starHover.hovered
                                ToolTip.delay: 400
                                ToolTip.text: "Rate " + (star.index + 1)
                            }
                        }
                    }

                    GridLayout {
                        visible: page.editing
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: Theme.gap
                        rowSpacing: 6

                        Repeater {
                            id: fields
                            model: [
                                { key: "title", name: "Title" },
                                { key: "authors", name: "Authors", hint: "Separate with ;" },
                                { key: "series", name: "Series" },
                                { key: "series_index", name: "Number in series" },
                                { key: "publisher", name: "Publisher" },
                                { key: "published", name: "Published" },
                                { key: "language", name: "Language" },
                                { key: "isbn", name: "ISBN" }
                            ]
                            delegate: RowLayout {
                                id: entry
                                required property var modelData
                                property alias value: input.text
                                Layout.fillWidth: true
                                Layout.columnSpan: 2
                                Label {
                                    Layout.preferredWidth: 120
                                    text: entry.modelData.name
                                    color: Theme.muted
                                    font.pixelSize: 12
                                }
                                Field {
                                    id: input
                                    Layout.fillWidth: true
                                    placeholderText: entry.modelData.hint || ""
                                    onCommitted: page.save()
                                }
                            }
                        }
                    }

                    Heading { text: "CATEGORY" }
                    Field {
                        id: categoryField
                        Layout.preferredWidth: 260
                        placeholderText: "None"
                        suggestions: page.details ? page.details.all_categories : []
                        text: page.book.category || ""
                        onCommitted: (name) => { page.details.setCategory(name); page.forceActiveFocus() }
                        // Typing breaks the binding above, so a change from
                        // elsewhere has to be written back in.
                        Connections {
                            target: page.details
                            function onChanged() { categoryField.text = page.book.category || "" }
                        }
                    }

                    Heading { text: "SHELVES" }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 6
                        Repeater {
                            model: page.details ? page.details.shelves : []
                            delegate: Chip {
                                required property var modelData
                                text: modelData.name
                                onClicked: page.filterPicked("shelf:" + modelData.id)
                                onRemoved: page.details.removeFromShelf(modelData.id)
                            }
                        }
                        Field {
                            id: shelfField
                            width: 160
                            implicitHeight: 24
                            placeholderText: "Add to a shelf"
                            suggestions: page.details ? page.details.all_shelves : []
                            onCommitted: (name) => { page.details.addToShelf(name); shelfField.text = "" }
                        }
                    }

                    Heading { text: "TAGS" }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 6
                        Repeater {
                            model: page.details ? page.details.tags : []
                            delegate: Chip {
                                required property var modelData
                                text: modelData.name
                                onClicked: page.filterPicked("tag:" + modelData.id)
                                onRemoved: page.details.removeTag(modelData.id)
                            }
                        }
                        Field {
                            id: tagField
                            width: 160
                            implicitHeight: 24
                            placeholderText: "Add a tag"
                            suggestions: page.details ? page.details.all_tags : []
                            onCommitted: (name) => { page.details.addTag(name); tagField.text = "" }
                        }
                    }

                    // What the model would file it under. Taken one by one.
                    Flow {
                        Layout.fillWidth: true
                        visible: page.can.filing === true && !page.editing
                        spacing: 6
                        FlatButton {
                            text: "Suggest category and tags"
                            enabled: page.librarian !== null && !page.librarian.filing
                            onClicked: page.librarian.suggestFiling()
                        }
                        FlatButton {
                            visible: page.librarian !== null && page.librarian.suggested_category !== ""
                            text: page.librarian ? "File under " + page.librarian.suggested_category : ""
                            onClicked: {
                                page.details.setCategory(page.librarian.suggested_category)
                                page.librarian.dropCategory()
                            }
                        }
                        Repeater {
                            model: page.librarian ? page.librarian.suggested_tags : []
                            delegate: FlatButton {
                                required property string modelData
                                text: "+ " + modelData
                                onClicked: {
                                    var tag = modelData
                                    page.details.addTag(tag)
                                    page.librarian.dropTag(tag)
                                }
                            }
                        }
                        Label {
                            height: 30
                            visible: text !== ""
                            verticalAlignment: Text.AlignVCenter
                            text: page.librarian ? page.librarian.filing_status : ""
                            color: Theme.muted
                            font.pixelSize: 12
                        }
                    }

                    Heading { text: "DESCRIPTION"; visible: page.editing || !!page.book.description }
                    Label {
                        Layout.fillWidth: true
                        visible: !page.editing && !!page.book.description
                        text: page.book.description || ""
                        // A description comes from inside a book file.
                        textFormat: Text.PlainText
                        color: Theme.text
                        font.pixelSize: 13
                        lineHeight: 1.35
                        wrapMode: Text.WordWrap
                    }
                    ScrollView {
                        visible: page.editing
                        Layout.fillWidth: true
                        Layout.preferredHeight: 160
                        TextArea {
                            id: descriptionField
                            wrapMode: TextArea.Wrap
                            textFormat: TextEdit.PlainText
                            color: Theme.text
                            font.pixelSize: 12
                            background: Rectangle {
                                color: Theme.background
                                border.width: 1
                                border.color: descriptionField.activeFocus ? Theme.accent : Theme.border
                                radius: Theme.radiusSm
                            }
                        }
                    }

                    Heading { text: "SIMILAR BOOKS"; visible: page.can.similar === true && !page.editing }
                    SimilarBooks {
                        Layout.fillWidth: true
                        visible: page.can.similar === true && !page.editing
                        librarian: page.librarian
                        onBookPicked: (bookId) => page.bookPicked(bookId)
                    }

                    Heading { text: "DETAILS"; visible: !page.editing }
                    Repeater {
                        model: page.editing ? [] : page.facts
                        delegate: RowLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: Theme.gap
                            Label {
                                Layout.preferredWidth: 90
                                Layout.alignment: Qt.AlignTop
                                text: parent.modelData.name
                                color: Theme.muted
                                font.pixelSize: 12
                            }
                            Label {
                                Layout.fillWidth: true
                                text: parent.modelData.value
                                textFormat: Text.PlainText
                                color: Theme.text
                                font.pixelSize: 12
                                wrapMode: Text.WrapAnywhere
                            }
                        }
                    }
                }
            }
        }
    }
}
