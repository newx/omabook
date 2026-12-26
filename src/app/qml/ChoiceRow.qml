import QtQuick
import QtQuick.Controls
import com.omabook.app

// A handful of named choices, one of them current. For settings with too few
// options to be worth a menu.
Row {
    id: choices

    property var options: []          // [{value, label}]
    property var current

    signal picked(var value)

    spacing: 4

    Repeater {
        model: choices.options

        delegate: Item {
            id: option
            required property var modelData
            readonly property bool on: modelData.value === choices.current

            width: label.implicitWidth + 20
            height: 28
            opacity: choices.enabled ? 1 : 0.45

            Rectangle {
                anchors.fill: parent
                radius: Theme.radiusSm
                color: option.on ? Theme.selected : hover.hovered ? Theme.surfaceHover : "transparent"
                border.width: 1
                border.color: option.on ? Theme.accent : Theme.border
            }
            HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: if (choices.enabled) choices.picked(option.modelData.value) }

            Label {
                id: label
                anchors.centerIn: parent
                text: option.modelData.label
                color: Theme.text
                font.pixelSize: 12
            }
        }
    }
}
