import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.omabook.app

// Make a shelf, or change one: a name, and for a smart shelf what it looks for.
Popup {
    id: dialog

    property var model: null          // the SidebarModel QObject
    property var categories: []       // [{id, name}]
    property var tags: []

    property int shelfId: 0
    property bool smart: false
    property var rule: ({})
    property string problem: ""

    signal saved(int shelfId)
    signal removed(int shelfId)

    modal: true
    focus: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(parent ? parent.width - 80 : 560, 560)
    padding: Theme.pad
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    background: PopupPanel { }

    function show(id) {
        var shelf = id > 0 ? dialog.model.shelf(id) : { name: "", smart: false, rule: {} }
        dialog.shelfId = id
        dialog.smart = shelf.smart
        dialog.rule = shelf.rule
        dialog.problem = ""
        nameField.text = shelf.name
        categoryField.text = nameFor(dialog.categories, shelf.rule.category_id)
        tagField.text = nameFor(dialog.tags, shelf.rule.tag_id)
        open()
        nameField.forceActiveFocus()
    }

    function nameFor(entries, id) {
        var found = entries.find((e) => e.id === id)
        return found ? found.name : ""
    }

    function set(key, value) {
        var next = Object.assign({}, dialog.rule)
        next[key] = value
        dialog.rule = next
    }

    // Typed by name and stored by id, so renaming a category keeps the shelf.
    function resolve(entries, name, kind) {
        if (name.trim() === "") return 0
        var wanted = name.trim().toLowerCase()
        var found = entries.find((e) => e.name.toLowerCase() === wanted)
        if (!found) dialog.problem = "There is no " + kind + " called " + name.trim() + "."
        return found ? found.id : -1
    }

    function save() {
        dialog.problem = ""
        var next = Object.assign({}, dialog.rule)
        if (dialog.smart) {
            next.category_id = resolve(dialog.categories, categoryField.text, "category")
            next.tag_id = resolve(dialog.tags, tagField.text, "tag")
            if (dialog.problem !== "") return
        }
        var result = dialog.model.saveShelf(dialog.shelfId, nameField.text, dialog.smart, next)
        if (result.error !== "") {
            dialog.problem = result.error
            return
        }
        dialog.close()
        dialog.saved(result.id)
    }

    component Entry: RowLayout {
        property string label: ""
        Layout.fillWidth: true
        spacing: Theme.gap
        Label {
            Layout.preferredWidth: 110
            text: parent.label
            color: Theme.muted
            font.pixelSize: 12
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        Label {
            text: dialog.shelfId > 0 ? "Shelf" : "New shelf"
            color: Theme.text
            font.pixelSize: 14
            font.bold: true
        }

        Entry {
            label: "Name"
            Field {
                id: nameField
                Layout.fillWidth: true
                placeholderText: "Shelf name"
                onCommitted: dialog.save()
            }
        }

        Entry {
            // Fixed once made: switching would throw a hand-made list away.
            visible: dialog.shelfId === 0
            label: "Filled"
            ChoiceRow {
                options: [{ value: false, label: "By hand" }, { value: true, label: "By a rule" }]
                current: dialog.smart
                onPicked: (value) => dialog.smart = value
            }
        }

        Label {
            Layout.fillWidth: true
            text: dialog.smart
                ? "Holds every book that meets all of these, kept up to date by itself."
                : "Drag books onto it, or add them from a book's page."
            color: Theme.muted
            wrapMode: Text.WordWrap
            font.pixelSize: 11
        }

        ColumnLayout {
            visible: dialog.smart
            Layout.fillWidth: true
            spacing: Theme.gap

            Entry {
                label: "Status"
                ChoiceRow {
                    options: [{ value: "", label: "Any" }, { value: "unread", label: "Unread" },
                              { value: "reading", label: "Reading" }, { value: "finished", label: "Finished" },
                              { value: "abandoned", label: "Set aside" }]
                    current: dialog.rule.status || ""
                    onPicked: (value) => dialog.set("status", value)
                }
            }
            Entry {
                label: "Format"
                ChoiceRow {
                    options: [{ value: "", label: "Any" }, { value: "epub", label: "EPUB" },
                              { value: "pdf", label: "PDF" }, { value: "mobi", label: "MOBI" },
                              { value: "azw3", label: "AZW3" }]
                    current: dialog.rule.format || ""
                    onPicked: (value) => dialog.set("format", value)
                }
            }
            Entry {
                label: "Rated at least"
                ChoiceRow {
                    options: [{ value: 0, label: "Any" }, { value: 1, label: "1" }, { value: 2, label: "2" },
                              { value: 3, label: "3" }, { value: 4, label: "4" }, { value: 5, label: "5" }]
                    current: dialog.rule.rating_min || 0
                    onPicked: (value) => dialog.set("rating_min", value)
                }
            }
            Entry {
                label: "Added"
                ChoiceRow {
                    options: [{ value: 0, label: "Any time" }, { value: 7, label: "Last week" },
                              { value: 30, label: "Last month" }, { value: 365, label: "Last year" }]
                    current: dialog.rule.added_within_days || 0
                    onPicked: (value) => dialog.set("added_within_days", value)
                }
            }
            Entry {
                label: "Only"
                ChoiceRow {
                    options: [{ value: "favorite", label: "Favorites" }]
                    current: dialog.rule.favorite ? "favorite" : ""
                    onPicked: dialog.set("favorite", !dialog.rule.favorite)
                }
                ChoiceRow {
                    options: [{ value: "missing", label: "Missing details" }]
                    current: dialog.rule.missing_details ? "missing" : ""
                    onPicked: dialog.set("missing_details", !dialog.rule.missing_details)
                }
            }
            Entry {
                label: "Category"
                Field {
                    id: categoryField
                    Layout.fillWidth: true
                    placeholderText: "Any category"
                    suggestions: dialog.categories.map((e) => e.name)
                }
            }
            Entry {
                label: "Tag"
                Field {
                    id: tagField
                    Layout.fillWidth: true
                    placeholderText: "Any tag"
                    suggestions: dialog.tags.map((e) => e.name)
                }
            }
        }

        Label {
            Layout.fillWidth: true
            visible: dialog.problem !== ""
            text: dialog.problem
            color: Theme.accent
            wrapMode: Text.WordWrap
            font.pixelSize: 12
        }

        RowLayout {
            spacing: Theme.gap
            FlatButton {
                visible: dialog.shelfId > 0
                text: "Delete shelf"
                tooltip: "Its books stay in the library."
                onClicked: { dialog.removed(dialog.shelfId); dialog.close() }
            }
            Item { Layout.fillWidth: true }
            FlatButton { text: "Cancel"; onClicked: dialog.close() }
            FlatButton { text: "Save shelf"; onClicked: dialog.save() }
        }
    }
}
