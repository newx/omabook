import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import com.omabook.app

// Settings: the choices that outlive a session.
Item {
    id: view

    property var library: null
    property OnlineMetadata online
    property DeviceServer devices
    property AiSettings ai

    readonly property bool ready: view.library !== null && view.library !== undefined

    FolderDialog {
        id: folderDialog
        title: "Choose a folder of books to import"
        onAccepted: {
            // FolderDialog yields a file:// URL; the setter wants a path.
            view.library.setLibraryFolder(selectedFolder.toString().replace(/^file:\/\//, ""))
        }
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: view.width
            spacing: 0

            // ---------------------------------------------------------------
            SettingsHeading { text: "LIBRARY" }

            SettingsRow {
                label: "Import folder"
                hint: "Books added here are found automatically on the next import."

                Label {
                    Layout.fillWidth: true
                    text: view.ready && view.library.library_folder !== ""
                        ? view.library.library_folder : "not set"
                    color: view.ready && view.library.library_folder !== "" ? Theme.text : Theme.muted
                    elide: Text.ElideRight
                    font.pixelSize: 12
                }

                FlatButton {
                    text: "Change…"
                    onClicked: folderDialog.open()
                }
            }

            SettingsRow {
                label: "Import now"
                hint: view.ready && view.library.library_folder === ""
                    ? "Choose a folder above first."
                    : "Rescans the folder and adds anything new."

                FlatButton {
                    text: "Import now"
                    enabled: view.ready && !view.library.busy && view.library.library_folder !== ""
                    onClicked: view.library.importDirectory()
                }

                Label {
                    Layout.fillWidth: true
                    visible: view.ready && view.library.busy
                    text: view.ready ? view.library.status_line : ""
                    color: Theme.muted
                    elide: Text.ElideRight
                    font.pixelSize: 12
                }
            }

            // ---------------------------------------------------------------
            SettingsHeading { text: "ONLINE BOOK DETAILS" }

            SettingsRow {
                label: "Look books up"
                hint: "Finds missing details and covers in Open Library. Sends the title, author and "
                    + "ISBN of the book being looked up, and nothing else. Never happens by itself."

                ChoiceRow {
                    options: [{ value: false, label: "Off" }, { value: true, label: "On" }]
                    current: view.online ? view.online.enabled : false
                    onPicked: (value) => view.online.enabled = value
                }
            }

            KeyRow {
                visible: view.online && view.online.enabled
                label: "Google Books key"
                hint: googleProblem || "Optional. Google no longer answers without one; with it, both are searched."
                stored: view.online ? view.online.has_google_key : false
                property string googleProblem: ""
                onSaveRequested: (key) => googleProblem = view.online.setGoogleKey(key)
            }

            SettingsRow {
                visible: view.online && view.online.enabled
                label: "Whole library"
                hint: "For books with no description or no cover. Only fills blanks, and only when the "
                    + "title and author leave no doubt."

                FlatButton {
                    text: view.online && view.online.filling ? "Stop" : "Fill in missing details"
                    enabled: view.online && (view.online.filling || !view.online.busy)
                    onClicked: view.online.filling ? view.online.stop() : view.online.fillLibrary()
                }
                Label {
                    Layout.fillWidth: true
                    text: view.online ? view.online.status_line : ""
                    color: Theme.muted
                    elide: Text.ElideRight
                    font.pixelSize: 12
                }
            }

            // ---------------------------------------------------------------
            AiSection { Layout.fillWidth: true; ai: view.ai }

            // ---------------------------------------------------------------
            SettingsHeading { text: "READING DEVICES" }

            SettingsRow {
                label: "Share with devices"
                hint: "Lets KOReader and other OPDS readers on your network browse and download these books, "
                    + "and keeps KOReader's place in step with yours. Only while this window is open."

                ChoiceRow {
                    options: [{ value: false, label: "Off" }, { value: true, label: "On" }]
                    current: view.devices ? view.devices.enabled : false
                    onPicked: (value) => view.devices.enabled = value
                }
                Label {
                    Layout.fillWidth: true
                    text: view.devices ? view.devices.error : ""
                    color: Theme.accent
                    elide: Text.ElideRight
                    font.pixelSize: 12
                }
            }

            SettingsRow {
                visible: view.devices && view.devices.enabled
                label: "Address"
                hint: "OPDS catalogue: the address with /opds after it. KOReader progress sync: the address alone, "
                    + "as the custom sync server; log in rather than register. If a device cannot connect, the "
                    + "firewall may need: sudo ufw allow " + (view.devices ? view.devices.port : "") + "/tcp"

                Label {
                    Layout.fillWidth: true
                    text: view.devices ? view.devices.addresses.join("   ") || "not on any network" : ""
                    color: Theme.text
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                }
            }

            SettingsRow {
                visible: view.devices && view.devices.enabled
                label: "Log in with"
                hint: "The connection is not encrypted, so share only on a network you trust."

                TextEdit {
                    text: view.devices ? view.devices.user + "  /  " + view.devices.password : ""
                    readOnly: true
                    selectByMouse: true
                    color: Theme.text
                    selectionColor: Theme.accent
                    font.pixelSize: 13
                    font.family: "monospace"
                }
                FlatButton {
                    text: "New password"
                    tooltip: "Every device has to log in again."
                    onClicked: view.devices.renewPassword()
                }
            }

            Item { Layout.preferredHeight: Theme.pad * 2 }
        }
    }
}
