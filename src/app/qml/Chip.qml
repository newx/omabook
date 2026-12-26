import QtQuick
import QtQuick.Controls
import com.omabook.app

// A small name with a way to take it off.
Rectangle {
    id: chip

    property string text: ""
    property bool removable: true

    signal removed()
    signal clicked()

    implicitWidth: label.implicitWidth + (removable ? 34 : 18)
    implicitHeight: 24
    radius: 12
    color: hover.hovered ? Theme.surfaceHover : Theme.surface
    border.width: 1
    border.color: Theme.border

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    // Not over the cross, or taking a tag off would also follow it.
    TapHandler {
        onTapped: (point) => {
            if (!chip.removable || point.position.x < cross.x) chip.clicked()
        }
    }

    Label {
        id: label
        anchors { left: parent.left; leftMargin: 9; verticalCenter: parent.verticalCenter }
        text: chip.text
        color: Theme.text
        font.pixelSize: 11
    }

    Item {
        id: cross
        visible: chip.removable
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        width: 22
        Label {
            anchors.centerIn: parent
            text: "×"
            color: crossHover.hovered ? Theme.text : Theme.muted
            font.pixelSize: 13
        }
        HoverHandler { id: crossHover }
        TapHandler { onTapped: chip.removed() }
    }
}
