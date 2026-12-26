import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.omabook.app

// The AI part of Settings: one switch for all of it, then the key, the models,
// and a switch for each feature.
ColumnLayout {
    id: section

    property AiSettings ai

    readonly property bool on: section.ai !== null && section.ai.enabled

    spacing: 0

    Component.onCompleted: if (section.on) section.ai.loadModels()
    onOnChanged: if (section.on) section.ai.loadModels()

    SettingsHeading { text: "AI" }

    SettingsRow {
        label: "AI features"
        hint: section.on
            ? "Text from your books goes to " + section.ai.provider_name + " when a feature below needs it. "
              + "Who may keep it is set in your account there."
            : "Off, nothing is sent anywhere. On, you bring a key of your own and choose which features to use."

        ChoiceRow {
            options: [{ value: false, label: "Off" }, { value: true, label: "On" }]
            current: section.on
            onPicked: (value) => section.ai.enabled = value
        }
    }

    // One provider is not a choice.
    SettingsRow {
        visible: section.on && section.ai.providers.length > 1
        label: "Provider"
        ChoiceRow {
            options: section.ai ? section.ai.providers : []
            current: section.ai ? section.ai.provider : ""
            onPicked: (value) => section.ai.provider = value
        }
    }

    KeyRow {
        visible: section.on
        label: section.ai ? section.ai.provider_name + " key" : ""
        stored: section.ai ? section.ai.has_key : false
        hint: section.ai ? section.ai.key_status || "Made at " + section.ai.keys_page
                           + ". Kept in a file only you can read, apart from the library." : ""
        onSaveRequested: (key) => section.ai.setKey(key)
    }

    SettingsRow {
        visible: section.on
        label: "Model for text"
        hint: section.ai ? modelHint(section.ai.chat_model, section.ai.chat_models, false) : ""
        Field {
            id: chatModel
            Layout.fillWidth: true
            text: section.ai ? section.ai.chat_model : ""
            suggestions: section.ai ? section.ai.chat_models : []
            onCommitted: (value) => section.ai.setChatModel(value)
        }
        FlatButton { text: "Use"; onClicked: section.ai.setChatModel(chatModel.text) }
    }

    SettingsRow {
        visible: section.on
        label: "Model for similarity"
        hint: section.ai ? modelHint(section.ai.embedding_model, section.ai.embedding_models, true) : ""
        Field {
            id: embeddingModel
            Layout.fillWidth: true
            text: section.ai ? section.ai.embedding_model : ""
            suggestions: section.ai ? section.ai.embedding_models : []
            onCommitted: (value) => section.ai.setEmbeddingModel(value)
        }
        FlatButton { text: "Use"; onClicked: section.ai.setEmbeddingModel(embeddingModel.text) }
    }

    // `models` is only there so that the binding notices the list arriving.
    function modelHint(model, models, forEmbedding) {
        var note = section.ai.modelNote(model, forEmbedding)
        return "In use: " + model + (note !== "" ? ", " + note : "") + ". Empty the box for the usual one."
    }

    // Typing breaks the binding on `text`, so a change from elsewhere, or
    // the default coming back, has to be put there by hand.
    Connections {
        target: section.ai
        function onChanged() {
            chatModel.text = section.ai.chat_model
            embeddingModel.text = section.ai.embedding_model
        }
    }

    Repeater {
        model: section.on ? section.ai.features : []

        delegate: SettingsRow {
            id: feature
            required property var modelData
            label: modelData.name
            hint: modelData.hint
            ChoiceRow {
                options: [{ value: false, label: "Off" }, { value: true, label: "On" }]
                current: feature.modelData.on
                onPicked: (value) => section.ai.setFeature(feature.modelData.id, value)
            }
        }
    }

    // Under the switch for it, which is the last one.
    ColumnLayout {
        Layout.fillWidth: true
        visible: section.on && section.ai.can.read_aloud === true
        onVisibleChanged: if (visible) aloud.loadVoices()
        Component.onCompleted: if (visible) aloud.loadVoices()
        spacing: 0

        ReadAloud { id: aloud; ai: section.ai }

        SettingsRow {
            label: "Voice from"
            hint: aloud.source === "local" ? "A Kokoro server at " + aloud.local_address + ". Nothing leaves this computer."
                : aloud.source === "system" ? "The desktop's own voice. Nothing leaves this computer."
                : "The text being read goes to " + section.ai.provider_name + "."
            ChoiceRow {
                options: [{ value: "provider", label: section.ai ? section.ai.provider_name : "" },
                          { value: "local", label: "This computer" },
                          { value: "system", label: "Desktop" }]
                current: aloud.source
                onPicked: (value) => aloud.source = value
            }
        }

        SettingsRow {
            visible: aloud.source === "provider"
            label: "Model for reading aloud"
            hint: "In use: " + aloud.model + (aloud.voices_note !== "" ? ", " + aloud.voices_note : "")
                  + ". Empty the box for the usual one."
            Field {
                id: speechModel
                Layout.fillWidth: true
                text: aloud.model
                suggestions: aloud.models
                onCommitted: (value) => aloud.setModel(value)
            }
            FlatButton { text: "Use"; onClicked: aloud.setModel(speechModel.text) }
        }

        SettingsRow {
            visible: aloud.source !== "system"
            label: "Voice"
            hint: aloud.source === "local" && aloud.voices_note !== "" ? aloud.voices_note
                : "In use: " + aloud.voice + (aloud.voices.length > 1 ? ", of " + aloud.voices.length + "." : ".")
            Field {
                id: voiceName
                Layout.fillWidth: true
                text: aloud.voice
                suggestions: aloud.voices
                onCommitted: (value) => aloud.setVoice(value)
            }
            FlatButton { text: "Use"; onClicked: aloud.setVoice(voiceName.text) }
        }

        // As above: typing breaks the binding.
        Connections {
            target: aloud
            function onSettingsChanged() {
                speechModel.text = aloud.model
                voiceName.text = aloud.voice
            }
        }
    }
}
