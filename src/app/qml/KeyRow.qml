import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.omabook.app

// A setting that holds a key to someone's service. The key is written and
// never shown again: all this knows is whether there is one.
SettingsRow {
    id: row

    property bool stored: false
    property string placeholder: "Paste a key"

    signal saveRequested(string key)

    Field {
        id: input
        Layout.fillWidth: true
        echoMode: TextInput.Password
        placeholderText: row.stored ? "A key is stored. Paste another to replace it." : row.placeholder
        onCommitted: row.save()
    }
    FlatButton {
        text: "Save"
        enabled: input.text.trim() !== ""
        onClicked: row.save()
    }
    FlatButton {
        visible: row.stored
        text: "Forget"
        onClicked: row.saveRequested("")
    }

    function save() {
        if (input.text.trim() === "") return
        row.saveRequested(input.text.trim())
        input.text = ""
    }
}
