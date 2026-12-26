import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.omabook.app

// The reader's "Aa" panel. Changes apply as they are made, with the page
// visible behind it, because a type size is chosen by looking at it.
Popup {
    id: popup

    property ReaderSettings settings
    /// A PDF is a picture of a page: there is no type in it to resize.
    property bool fixedLayout: false

    padding: Theme.pad
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    background: Rectangle {
        color: Theme.background
        border.width: 1
        border.color: Theme.border
        radius: Theme.radius
    }

    component Name: Label {
        color: Theme.muted
        font.pixelSize: 12
        Layout.preferredWidth: 90
    }

    component Stepper: RowLayout {
        id: stepper
        property string shown: ""
        signal stepped(int direction)
        spacing: 4
        FlatButton { text: "−"; onClicked: stepper.stepped(-1) }
        Label {
            text: stepper.shown
            color: Theme.text
            font.pixelSize: 12
            horizontalAlignment: Text.AlignHCenter
            Layout.preferredWidth: 56
        }
        FlatButton { text: "+"; onClicked: stepper.stepped(1) }
    }

    ColumnLayout {
        spacing: Theme.gap

        Label {
            visible: popup.fixedLayout
            text: "This book has fixed pages, so its type cannot be changed."
            color: Theme.muted
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            Layout.preferredWidth: 300
        }

        GridLayout {
            columns: 2
            enabled: !popup.fixedLayout
            opacity: enabled ? 1 : 0.45
            columnSpacing: Theme.gap
            rowSpacing: Theme.gap

            Name { text: "Text size" }
            Stepper {
                shown: popup.settings.font_size + "%"
                onStepped: (d) => popup.settings.font_size += d * 10
            }

            Name { text: "Line spacing" }
            Stepper {
                shown: popup.settings.line_spacing.toFixed(1)
                onStepped: (d) => popup.settings.line_spacing =
                    Math.round((popup.settings.line_spacing + d * 0.1) * 10) / 10
            }

            Name { text: "Line width" }
            Stepper {
                shown: popup.settings.text_width + "px"
                onStepped: (d) => popup.settings.text_width += d * 80
            }

            Name { text: "Typeface" }
            ChoiceRow {
                options: [{ value: "", label: "Book" }, { value: "serif", label: "Serif" },
                          { value: "sans", label: "Sans" }]
                current: popup.settings.font
                onPicked: (value) => popup.settings.font = value
            }

            Name { text: "Page" }
            ChoiceRow {
                options: [{ value: "auto", label: "Auto" }, { value: "light", label: "Light" },
                          { value: "sepia", label: "Sepia" }, { value: "dark", label: "Dark" }]
                current: popup.settings.page
                onPicked: (value) => popup.settings.page = value
            }

            Name { text: "Alignment" }
            ChoiceRow {
                options: [{ value: false, label: "Left" }, { value: true, label: "Justified" }]
                current: popup.settings.justify
                onPicked: (value) => popup.settings.justify = value
            }
        }

        FlatButton {
            text: "Reset"
            enabled: !popup.fixedLayout
            onClicked: popup.settings.reset()
        }
    }
}
