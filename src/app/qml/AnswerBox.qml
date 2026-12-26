import QtQuick
import com.omabook.app

// Where an answer from the model lands. A card of its own, because it is
// quoted from somewhere else and is not the app speaking.
Rectangle {
    id: box

    property string text: ""

    implicitHeight: body.implicitHeight + 2 * Theme.pad
    radius: Theme.radiusSm
    color: Theme.surfaceHover

    // Selectable, to copy from.
    TextEdit {
        id: body
        x: Theme.pad
        y: Theme.pad
        width: box.width - 2 * Theme.pad
        text: box.text
        readOnly: true
        selectByMouse: true
        wrapMode: Text.WordWrap
        color: Theme.text
        selectionColor: Theme.accent
        font.pixelSize: 13
        // Never as markup: an image in it would be a request to somebody.
        textFormat: TextEdit.PlainText
    }
}
