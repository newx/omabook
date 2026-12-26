import QtQuick

// What makes something clickable. Fills its parent; `clicked` is the event.
//
// Not a TapHandler, although it looks like the modern choice. A tap handler
// only watches a press, and Qt shows every press to every one of them under the
// pointer, accepted or not. A button on a book card pressed the card as well,
// and a click in a dialog opened the book behind it. A MouseArea takes the
// press, and nothing below hears of it.
MouseArea {
    anchors.fill: parent
}
