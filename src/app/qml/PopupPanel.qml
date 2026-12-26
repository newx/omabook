import QtQuick
import com.omabook.app

// The background of every popup. The press area is the point of it:
// a click on an empty part of a popup would otherwise land on what is behind.
Rectangle {
    color: Theme.background
    border.width: 1
    border.color: Theme.border
    radius: Theme.radius

    PressArea { }
}
