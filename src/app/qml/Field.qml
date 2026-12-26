import QtQuick
import QtQuick.Controls
import com.omabook.app

// A single-line text field in the app's own colours. With `suggestions` it
// offers the ones that match as you type, and still takes anything.
TextField {
    id: field

    property var suggestions: []

    /// Return pressed, or a suggestion picked.
    signal committed(string value)

    readonly property var matches: {
        var typed = field.text.trim().toLowerCase()
        if (typed === "" || !field.activeFocus) return []
        var out = []
        for (var i = 0; i < field.suggestions.length && out.length < 6; i++) {
            var name = field.suggestions[i]
            if (name.toLowerCase().indexOf(typed) !== -1 && name.toLowerCase() !== typed)
                out.push(name)
        }
        return out
    }

    implicitHeight: 30
    leftPadding: 8
    rightPadding: 8
    color: Theme.text
    placeholderTextColor: Theme.muted
    selectionColor: Theme.accent
    font.pixelSize: 12
    background: Rectangle {
        color: Theme.background
        border.width: 1
        border.color: field.activeFocus ? Theme.accent : Theme.border
        radius: Theme.radiusSm
    }

    onAccepted: field.committed(field.text.trim())

    Popup {
        y: field.height + 2
        width: field.width
        padding: 4
        // Never takes the keyboard: typing has to go on while it is open.
        focus: false
        closePolicy: Popup.NoAutoClose
        visible: field.matches.length > 0

        background: Rectangle {
            PressArea { }
            color: Theme.surface
            border.width: 1
            border.color: Theme.border
            radius: Theme.radiusSm
        }

        contentItem: Column {
            Repeater {
                model: field.matches
                delegate: Item {
                    id: option
                    required property string modelData
                    width: field.width - 8
                    height: 26

                    Rectangle {
                        anchors.fill: parent
                        radius: Theme.radiusSm
                        color: hover.hovered ? Theme.surfaceHover : "transparent"
                    }
                    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                    PressArea {
                        onClicked: {
                            var picked = option.modelData
                            field.text = picked
                            field.committed(picked)
                        }
                    }
                    Label {
                        anchors { fill: parent; leftMargin: 6 }
                        verticalAlignment: Text.AlignVCenter
                        text: option.modelData
                        color: Theme.text
                        elide: Text.ElideRight
                        font.pixelSize: 12
                    }
                }
            }
        }
    }
}
