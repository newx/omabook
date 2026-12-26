import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.omabook.app

// Name something: a category or tag being renamed, or a new thing being made.
Popup {
    id: dialog

    property string heading: ""
    property string hint: ""
    property string saveText: "Save"
    /// Offer to delete the thing being named. The caller explains what that
    /// costs through `hint`.
    property bool removable: false

    signal saved(string name)
    signal removeRequested()

    modal: true
    focus: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(parent ? parent.width - 80 : 420, 420)
    padding: Theme.pad
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    background: Rectangle {
        color: Theme.background
        border.width: 1
        border.color: Theme.border
        radius: Theme.radius
    }

    function show(name) {
        field.text = name || ""
        open()
        field.forceActiveFocus()
        field.selectAll()
    }

    function save() {
        if (field.text.trim() === "") return
        dialog.saved(field.text.trim())
        dialog.close()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        Label {
            text: dialog.heading
            font.pixelSize: 14
            font.bold: true
            color: Theme.text
        }
        Field {
            id: field
            Layout.fillWidth: true
            onCommitted: dialog.save()
        }
        Label {
            Layout.fillWidth: true
            visible: dialog.hint !== ""
            text: dialog.hint
            wrapMode: Text.WordWrap
            color: Theme.muted
            font.pixelSize: 11
        }
        RowLayout {
            spacing: Theme.gap
            FlatButton {
                visible: dialog.removable
                text: "Delete"
                onClicked: { dialog.removeRequested(); dialog.close() }
            }
            Item { Layout.fillWidth: true }
            FlatButton { text: "Cancel"; onClicked: dialog.close() }
            FlatButton {
                text: dialog.saveText
                enabled: field.text.trim() !== ""
                onClicked: dialog.save()
            }
        }
    }
}
