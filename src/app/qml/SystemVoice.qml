import QtQuick
import QtTextToSpeech

// The desktop's own voice. Apart from VoicePlayer because it is another
// package, and most who read aloud will want neither the package nor the voice.
Item {
    id: voice

    property real speed: 1

    signal finished()
    signal failed(string message)

    // Ready is also what it is before anything was said, and after a stop.
    property bool saying: false

    function say(text) {
        if (!voice.findVoice()) {
            voice.failed("No desktop voice is installed. speech-dispatcher or flite brings one.")
            return
        }
        voice.saying = true
        engine.say(text)
    }
    // Qt prefers speech-dispatcher whether or not it is there to talk to, and
    // flite can be fine beside it. "mock" is Qt's own, for tests.
    function findVoice() {
        if (engine.availableVoices().length > 0) return true
        for (const name of engine.availableEngines()) {
            if (name === "mock" || name === engine.engine) continue
            engine.engine = name
            if (engine.availableVoices().length > 0) return true
        }
        return false
    }
    function pause(paused) { if (paused) engine.pause(); else engine.resume() }
    function silence() { voice.saying = false; engine.stop() }

    TextToSpeech {
        id: engine
        // -1 to 1, where 0 is the usual rate.
        rate: voice.speed >= 1 ? voice.speed - 1 : (voice.speed - 1) * 2
        onStateChanged: {
            if (state === TextToSpeech.Ready && voice.saying) {
                voice.saying = false
                voice.finished()
            } else if (state === TextToSpeech.Error && voice.saying) {
                voice.saying = false
                voice.failed("The system voice failed: " + engine.errorString())
            }
        }
    }
}
