import QtQuick
import QtMultimedia

// Plays what the voice made. In a file of its own, and loaded only to read
// aloud, so that a machine without qt6-multimedia still has a reader.
Item {
    id: voice

    property real speed: 1

    signal finished()
    signal failed(string message)

    function play(path) {
        player.stop()
        player.source = "file://" + path
        player.play()
    }
    function pause(paused) { if (paused) player.pause(); else player.play() }
    function silence() { player.stop() }

    MediaPlayer {
        id: player
        audioOutput: AudioOutput { }
        // Faster, not higher.
        pitchCompensation: true
        playbackRate: voice.speed
        onMediaStatusChanged: if (mediaStatus === MediaPlayer.EndOfMedia) voice.finished()
        onErrorOccurred: (error, message) => voice.failed("The voice could not be played: " + message)
    }
}
