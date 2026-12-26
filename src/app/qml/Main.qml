import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import com.omabook.app

ApplicationWindow {
    id: window
    width: 1240
    height: 780
    visible: true
    title: readerLoader.active ? "OmaBooks: " + readerLoader.bookTitle : "OmaBooks"

    color: Theme.background

    LibraryModel { id: library }
    SidebarModel { id: sidebarData }
    ThemeModel { id: themeModel }
    NotesModel { id: notesModel }
    ReadingStatsModel { id: readingStats }
    WishlistModel { id: wishlistModel }
    AiSettings {
        id: aiSettings
        // The page went with the switch.
        onChanged: if (window.showingAsk && !can.ask_library) sidebarView.pick("all")
    }
    AiLibrary {
        id: librarian
        ai: aiSettings
        onLibraryChanged: sidebarData.reload()
    }
    DeviceServer {
        id: deviceServer
        onProgressMoved: { library.reload(); sidebarData.reload(); window.refreshDetails() }
    }
    OnlineMetadata {
        id: online
        onApplied: (bookId) => {
            library.reload()
            if (bookId === bookDetails.book_id) window.refreshDetails()
        }
    }
    BookDetailsModel {
        id: bookDetails
        onLibraryChanged: { library.reload(); sidebarData.reload() }
        onChanged: librarian.showBook(book_id)
    }

    // Which view the content area shows. Some sidebar rows are destinations
    // rather than library filters, so they are tracked separately.
    property bool showingNotes: sidebarView.current === "notes"
    property bool showingSettings: sidebarView.current === "settings"
    property bool showingHome: sidebarView.current === "home"
    property bool showingWishlist: sidebarView.current === "wishlist"
    property bool showingAsk: sidebarView.current === "ask"
    /// The grid, as against one of the pages that take its place.
    readonly property bool showingBooks: !showingNotes && !showingSettings && !showingHome
                                         && !showingWishlist && !showingAsk && !showingDetails
    /// The grid the keyboard moves in: Home has one of its own.
    readonly property var bookGrid: showingHome && homeLoader.item ? homeLoader.item.grid : grid
    /// A book's own page, over whichever list it was opened from.
    property bool showingDetails: false

    function openDetails(bookId) {
        bookDetails.load(bookId)
        window.showingDetails = bookDetails.book_id > 0
        if (window.showingDetails) detailsView.forceActiveFocus()
    }

    function closeDetails() {
        window.showingDetails = false
        detailsView.editing = false
        bookGrid.forceActiveFocus()
    }

    // Taking a book off a page that is showing it.
    function refreshDetails() { if (window.showingDetails) bookDetails.reload() }

    function reportSidebar(problem) {
        if (problem !== "") console.warn("sidebar:", problem)
        library.reload()
        sidebarData.reload()
        refreshDetails()
    }
    /// The queue is the one list ordered by hand, so it alone can be dragged.
    property bool showingQueue: sidebarView.current === "queue" && library.search === ""
    /// True while a card is being dragged: the grid must stop flicking, or it
    /// takes the drag away from the card halfway through.
    property bool queueDragging: false
    /// The book a probe is dragging, so a synthetic drag goes through the same
    /// Drag and DropArea path a mouse does. Identified by book rather than by
    /// row, because the rows move underneath it.
    property int probeDragBookId: -1

    // The Theme singleton holds the palette; ThemeModel holds the choice.
    Binding { target: Theme; property: "dark";   value: themeModel.dark }
    Binding { target: Theme; property: "accent"; value: themeModel.accent }
    Binding { target: Theme; property: "paletteBackground";      value: themeModel.background }
    Binding { target: Theme; property: "paletteDarkBackground";  value: themeModel.dark_background }
    Binding { target: Theme; property: "paletteDarkerBackground"; value: themeModel.darker_background }
    Binding { target: Theme; property: "paletteSelection";       value: themeModel.selection }
    Binding { target: Theme; property: "paletteForeground";      value: themeModel.foreground }
    Binding { target: Theme; property: "muted";                  value: themeModel.muted }

    function refresh() {
        library.reload()
        sidebarData.reload()
        notesModel.reload()
        refreshDetails()
    }

    function reloadSidebar() { sidebarData.reload() }

    // Single-statement wrappers for the grid delegate's favourite/queue
    // handlers below. A multi-statement `onFavoriteToggled: { ... }` block
    // nested two components deep (GridView's required-property delegate,
    // then the BookCard instance inside it) only resolves the *first*
    // identifier it references from an outer scope; the qmlcachegen-compiled
    // signal handler at that depth otherwise throws "X is not defined" on
    // anything after the first statement. Root cause not fully chased down —
    // it reproduces on unmodified HEAD too — but routing through one
    // window-level call sidesteps it, since window's own top-level functions
    // resolve `library` and `sidebarData` the normal way.
    function toggleFavoriteAndRefreshSidebar(bookId) {
        library.toggleFavorite(bookId)
        reloadSidebar()
        refreshDetails()
    }

    function toggleQueuedAndRefreshSidebar(bookId) {
        library.toggleQueued(bookId)
        reloadSidebar()
        refreshDetails()
    }

    // Removing cannot be undone, and the delete button sits beside two that
    // can — hence always through the confirm dialog, never straight away.
    function requestDeleteBook(bookId, title) {
        confirmDelete.pendingId = bookId
        confirmDelete.ask(
            "Remove “" + title + "”?",
            "It leaves your library along with its reading position, highlights "
            + "and notes. The file on disk is not deleted, so importing that "
            + "folder again brings the book back.")
    }

    /// Escape from the sidebar or the grid: give up keyboard focus entirely
    /// rather than hand it to some other specific control, and drop an active
    /// search along with it. `focusSink` is an otherwise-inert Item that exists
    /// only to be "nothing in particular" for focus to land on.
    function clearLibraryFocus() {
        if (library.search !== "") library.setSearchAndReload("")
        sidebarView.searchField.text = ""
        focusSink.forceActiveFocus()
    }

    // The library-wide single-letter shortcuts, guarded and factored into
    // named functions rather than left inline on their Shortcut items: it
    // gives --probe-keys the exact same guarded call to drive, instead of a
    // second copy of the guard that could drift out of sync with the real one.
    readonly property bool librarySafe: !readerLoader.active && !confirmDelete.opened
                                       && !renameDialog.opened && !shelfDialog.opened
                                       && !window.showingDetails
    readonly property bool globalShortcutsAllowed: librarySafe && !sidebarView.searchField.hasFocus

    /// "s": jump to the sidebar. Returns whether it actually fired, so a
    /// probe can tell a swallowed key (search field focused) from a real one.
    function pressS() {
        if (!globalShortcutsAllowed) return false
        sidebarView.focusFirst()
        return true
    }

    /// "l": jump to the grid, always landing on the first book.
    function pressL() {
        if (!globalShortcutsAllowed) return false
        bookGrid.forceActiveFocus()
        bookGrid.currentIndex = bookGrid.count > 0 ? 0 : -1
        return true
    }

    /// Left arrow's grid-to-sidebar hop, from the grid's own Keys.onPressed.
    /// Returns whether it fired, so the caller knows whether to accept the
    /// event or let GridView's own arrow handling move left by one. Columns
    /// come from the view's real geometry (width / cellWidth), not a
    /// hardcoded count, because the window is resizable and GridView
    /// reflows; Math.max(1, ...) guards a zero or negative result.
    function pressGridLeft() {
        var columns = Math.max(1, Math.floor(bookGrid.width / bookGrid.cellWidth))
        if (bookGrid.currentIndex > 0 && bookGrid.currentIndex % columns !== 0) return false
        if (bookGrid.currentIndex < 0 && !showingHome) return false
        sidebarView.focusSelected()
        return true
    }

    /// The keys both grids share. Moving is GridView's own; what is left is the
    /// actions on the focused card, and giving up focus on Escape.
    function bookGridKey(event) {
        if (event.key === Qt.Key_Escape) {
            clearLibraryFocus()
            event.accepted = true
            return
        }
        // Not the leftmost column: leave the event un-accepted so GridView's
        // own arrow handling moves left by one.
        if (event.key === Qt.Key_Left && pressGridLeft()) {
            event.accepted = true
            return
        }
        var focusedCell = bookGrid.itemAtIndex(bookGrid.currentIndex)
        if (!focusedCell) return
        if (event.key === Qt.Key_O || event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
            focusedCell.card.opened()
        else if (event.key === Qt.Key_F)
            focusedCell.card.favoriteToggled()
        else if (event.key === Qt.Key_I)
            focusedCell.card.detailsRequested()
        else if (event.key === Qt.Key_Q)
            focusedCell.card.queueToggled()
        else if (event.key === Qt.Key_D || event.key === Qt.Key_Delete)
            focusedCell.card.deleteRequested()
        else
            return
        event.accepted = true
    }

    /// Ctrl+F: no single-letter collision risk, so it only needs the dialog
    /// and reader guard, not the search-field one.
    function pressCtrlF() {
        if (!librarySafe) return false
        sidebarView.searchField.focusAndSelectAll()
        return true
    }

    Connections {
        target: library
        // The import runs off the UI thread; refresh the sidebar when it lands.
        function onBusyChanged() {
            if (library.busy) return
            sidebarData.reload()
            // What was just imported may be something that was wanted.
            wishlistModel.reload()
        }
    }

    Component.onCompleted: {
        refresh()

        // Follow the desktop from here on: omarchy-theme-set rewrites the
        // palette under a running app, and nothing re-read it until now.
        themeModel.followSystemTheme()

        // Open straight onto a sidebar destination — "notes", "settings",
        // "queue" — so any page can be reached without clicking to it.
        var showIdx = Qt.application.arguments.indexOf("--show")
        if (showIdx !== -1 && showIdx + 1 < Qt.application.arguments.length)
            sidebarView.pick(Qt.application.arguments[showIdx + 1])

        var detailsIdx = Qt.application.arguments.indexOf("--details")
        if (detailsIdx !== -1 && detailsIdx + 1 < Qt.application.arguments.length)
            window.openDetails(parseInt(Qt.application.arguments[detailsIdx + 1]))

        var openIdx = Qt.application.arguments.indexOf("--open")
        if (openIdx !== -1 && openIdx + 1 < Qt.application.arguments.length)
            readerLoader.open(parseInt(Qt.application.arguments[openIdx + 1]))

        // Async-import probe: start an import and count event-loop ticks while
        // it runs. A blocking import would tick zero times.
        if (Qt.application.arguments.indexOf("--probe-import") !== -1) {
            probeTicks.start()
            library.importDirectory(Qt.application.arguments[
                Qt.application.arguments.indexOf("--probe-import") + 1])
        }

        if (Qt.application.arguments.indexOf("--probe-queue") !== -1) queueProbe.start()

        if (Qt.application.arguments.indexOf("--probe-keys") !== -1) probeKeysStart.start()


        // Open-note probe: take a stored annotation by id and open it exactly
        // as the Highlights view does, so the reported landing CFI can be
        // compared with the one that was asked for. This is the check that
        // would have caught the reader opening every highlight at the last
        // reading position.
        var noteIdx = Qt.application.arguments.indexOf("--probe-open-note")
        if (noteIdx !== -1 && noteIdx + 1 < Qt.application.arguments.length)
            window.probeOpenNote(parseInt(Qt.application.arguments[noteIdx + 1]))

        if (Qt.application.arguments.indexOf("--headless-check") !== -1) {
            console.log("SLICE count:", library.count,
                        "| notes:", notesModel.count,
                        "| theme:", themeModel.theme_name, themeModel.mode, themeModel.dark,
                        "| categories:", sidebarData.categories_json,
                        "| tags:", sidebarData.tags_json)
            Qt.callLater(Qt.quit)
        }
    }

    // Queue probe: switch to the reading queue and drag a card through the
    // same Drag and DropArea path a mouse takes, then report the order the
    // grid ends up in. What the database holds is checked from outside.
    function queueOrder() {
        var out = []
        for (var i = 0; i < library.count; i++) {
            var cell = grid.itemAtIndex(i)
            out.push(cell ? cell.card.queuePosition + ":" + cell.model.title.substring(0, 14)
                          : "?")
        }
        return out.join("  ")
    }

    Timer {
        id: queueProbe
        interval: 1200
        running: false
        onTriggered: {
            sidebarView.pick("queue")
            queueProbeDrag.start()
        }
    }

    Timer {
        id: queueProbeDrag
        interval: 600
        onTriggered: {
            console.log("PROBE-QUEUE panel:", window.showingQueue ? "shown" : "HIDDEN",
                        "| queued:", library.count)
            console.log("PROBE-QUEUE before:", window.queueOrder())

            var from = 0, to = 3
            var source = grid.itemAtIndex(from)
            var target = grid.itemAtIndex(to)
            if (!source || !target) {
                console.log("PROBE-QUEUE result: FAILED — fewer than", to + 1, "books queued")
                Qt.exit(1)
                return
            }

            // Exactly what the handler does: hold the card, and move it over
            // the cell it is being dropped onto.
            window.probeDragBookId = source.model.bookId
            source.card.x = target.x
            source.card.y = target.y
            queueProbeReport.start()
        }
    }

    Timer {
        id: queueProbeReport
        // Long enough for the view to relayout: the badges follow the move at
        // once, but the view's own index-to-item map settles a frame later.
        interval: 400
        onTriggered: {
            window.probeDragBookId = -1   // the drop
            console.log("PROBE-QUEUE after: ", window.queueOrder())
            Qt.exit(0)
        }
    }

    // Keyboard-navigation probe: drives the same guarded functions and
    // GridView/Sidebar entry points the real key bindings call — not raw
    // QKeyEvents, which QML has no way to synthesize without pulling in
    // QtTest — and reports pass/fail per assertion so this is regression
    // testable without a human at the keyboard.
    property bool probeKeysOk: true
    property int probeKeysFavCellIndex: -1
    property bool probeKeysFavBefore: false

    function probeAssert(name, condition, detail) {
        console.log("PROBE-KEYS", name + ":", condition ? "PASS" : "FAIL",
                    detail !== undefined ? detail : "")
        if (!condition) window.probeKeysOk = false
    }

    function probeKeysRun() {
        // A TextField with focus must swallow "s" rather than move focus —
        // the most likely bug in the whole feature, so it goes first.
        sidebarView.searchField.focusAndSelectAll()
        probeAssert("search field takes focus", sidebarView.searchField.hasFocus === true)
        var swallowed = window.pressS()
        probeAssert("s is swallowed while the search field is focused", swallowed === false,
                    "pressS() returned " + swallowed)
        probeAssert("sidebar row focus untouched while typing",
                    sidebarView.focusedIndex === -1, "focusedIndex=" + sidebarView.focusedIndex)

        // Back to neutral, then "s" for real: it should focus the sidebar.
        focusSink.forceActiveFocus()
        probeAssert("search field released", sidebarView.searchField.hasFocus === false)
        var focusedSidebar = window.pressS()
        probeAssert("s focuses the sidebar",
                    focusedSidebar === true && sidebarView.activeFocus === true,
                    "pressS()=" + focusedSidebar + " sidebar.activeFocus=" + sidebarView.activeFocus)
        probeAssert("s lands on the first row", sidebarView.focusedIndex === 0,
                    "focusedIndex=" + sidebarView.focusedIndex)

        // Down, then Return, changes the sidebar selection.
        var beforeFilter = sidebarView.current
        sidebarView.moveFocus(1)
        sidebarView.moveFocus(1)
        probeAssert("down moves sidebar focus", sidebarView.focusedIndex === 2,
                    "focusedIndex=" + sidebarView.focusedIndex)
        sidebarView.activateFocused()
        probeAssert("return activates the focused row",
                    sidebarView.current === "favorites" && sidebarView.current !== beforeFilter,
                    "current: " + beforeFilter + " -> " + sidebarView.current)
        probeAssert("the activated filter reached the library",
                    library.filter === "favorites", "library.filter=" + library.filter)

        // Right from the sidebar hops to the grid, exactly like "l".
        sidebarView.rightPressed()
        probeAssert("right from the sidebar moves focus to the grid",
                    grid.activeFocus === true && grid.currentIndex >= 0,
                    "grid.activeFocus=" + grid.activeFocus + " currentIndex=" + grid.currentIndex)

        // Left from the leftmost column (index 0) hops back to the sidebar,
        // and must land on "favorites" — the row already selected above —
        // not silently reset to the first row.
        var leftFromEdge = window.pressGridLeft()
        probeAssert("left from the leftmost column moves focus to the sidebar",
                    leftFromEdge === true && sidebarView.activeFocus === true,
                    "pressGridLeft()=" + leftFromEdge + " sidebar.activeFocus=" + sidebarView.activeFocus)
        probeAssert("returning to the sidebar preserves the selected row",
                    sidebarView.focusedIndex === 2 && sidebarView.current === "favorites",
                    "focusedIndex=" + sidebarView.focusedIndex + " current=" + sidebarView.current)

        // Back in the grid, one book right of the edge: Left there must only
        // move one book, not leave the grid — the check that catches an
        // over-eager implementation of the leftmost test.
        window.pressL()
        grid.moveCurrentIndexRight()
        var beforeInteriorLeft = grid.currentIndex
        var leftInterior = window.pressGridLeft()
        probeAssert("left from a non-leftmost book stays in the grid",
                    leftInterior === false && grid.activeFocus === true,
                    "pressGridLeft()=" + leftInterior + " grid.activeFocus=" + grid.activeFocus)
        grid.moveCurrentIndexLeft()
        probeAssert("left from a non-leftmost book moves one book left",
                    grid.currentIndex === beforeInteriorLeft - 1,
                    beforeInteriorLeft + " -> " + grid.currentIndex)

        // Grid tests need every book on screen, not whatever "favorites" left.
        sidebarView.pick("all")

        // "l" focuses the grid, on its first book.
        var focusedGrid = window.pressL()
        probeAssert("l focuses the grid",
                    focusedGrid === true && grid.activeFocus === true,
                    "pressL()=" + focusedGrid + " grid.activeFocus=" + grid.activeFocus)
        probeAssert("l lands on the first book", grid.currentIndex === 0,
                    "currentIndex=" + grid.currentIndex)

        // Right moves currentIndex by one, via GridView's own geometry —
        // exactly what its built-in arrow-key handling calls internally.
        var beforeIndex = grid.currentIndex
        grid.moveCurrentIndexRight()
        probeAssert("right moves grid focus by one", grid.currentIndex === beforeIndex + 1,
                    beforeIndex + " -> " + grid.currentIndex)

        // "f" flips favourite on the focused card — checked next tick, since
        // the toggle round-trips through the library model.
        var cell = grid.itemAtIndex(grid.currentIndex)
        probeAssert("a focused card exists", !!cell, "currentIndex=" + grid.currentIndex)
        if (cell) {
            probeKeysFavCellIndex = grid.currentIndex
            probeKeysFavBefore = cell.model.isFavorite
            cell.card.favoriteToggled()
        }

        // "d" never deletes outright — it must go through confirmDelete, same
        // as the trash icon does. Refetch the delegate fresh rather than
        // reusing `cell`: the favourite toggle above may have reset the model.
        var deleteCell = grid.itemAtIndex(grid.currentIndex)
        probeAssert("a card to delete-test exists", !!deleteCell,
                    "currentIndex=" + grid.currentIndex)
        if (deleteCell) {
            deleteCell.card.deleteRequested()
            probeAssert("d opens the confirm dialog rather than deleting outright",
                        confirmDelete.opened === true,
                        "opened=" + confirmDelete.opened + " heading=" + confirmDelete.heading)
            confirmDelete.close()   // decline — this is a check, not a real delete
        }
    }

    function probeKeysFinish() {
        var cell = grid.itemAtIndex(probeKeysFavCellIndex)
        if (cell) {
            probeAssert("f flips the focused book's favourite state",
                        cell.model.isFavorite !== probeKeysFavBefore,
                        probeKeysFavBefore + " -> " + cell.model.isFavorite)
            cell.card.favoriteToggled()   // leave the scratch library as found
        } else {
            probeAssert("f flips the focused book's favourite state", false,
                        "card no longer at index " + probeKeysFavCellIndex)
        }
        console.log("PROBE-KEYS result:", window.probeKeysOk ? "ALL PASS" : "FAILED")
        Qt.exit(window.probeKeysOk ? 0 : 1)
    }

    Timer {
        id: probeKeysStart
        // Long enough for the initial library load to populate the grid, so
        // itemAtIndex has real delegates to hand back.
        interval: 800
        onTriggered: {
            window.probeKeysRun()
            probeKeysSettle.start()
        }
    }

    Timer {
        id: probeKeysSettle
        interval: 200
        onTriggered: window.probeKeysFinish()
    }

    /// Opens one stored annotation the way NotesView does, and reports where
    /// the reader actually landed against where it was told to go.
    function probeOpenNote(noteId) {
        var note = notesModel.noteById(noteId)
        var target = note.cfi || ""
        var book = note.bookId || 0
        if (book <= 0 || target === "") {
            console.log("PROBE-NOTE result: FAILED — no note", noteId)
            Qt.exit(1)
            return
        }
        console.log("PROBE-NOTE asked:", target)
        readerLoader.open(book, target)
        probeNoteReport.start()
    }

    Timer {
        id: probeNoteReport
        // Long enough for the page to open the book and settle on the target;
        // a PDF section takes noticeably longer than a reflowable chapter.
        interval: 6000
        onTriggered: {
            var landed = readerLoader.item ? readerLoader.item.landedCfi() : ""
            console.log("PROBE-NOTE landed:", landed)
            // Landing on the passage is only half of it: the highlight has to
            // be painted there too, and a failed draw is swallowed by design
            // so a section that has not rendered yet can be retried later.
            // Count what foliate's overlayer actually drew.
            if (readerLoader.item) {
                readerLoader.item.countDrawnHighlights(function (drawn) {
                    console.log("PROBE-NOTE drawn:", drawn)
                    // Landing is the assertion; painting is reported but not
                    // required, because foliate cannot paint into a
                    // fixed-layout book at all and a PDF would fail forever.
                    console.log("PROBE-NOTE result:", landed !== "" ? "OPENED" : "NO LOCATION")
                    Qt.exit(landed !== "" ? 0 : 1)
                })
            } else {
                console.log("PROBE-NOTE result: NO READER")
                Qt.exit(1)
            }
        }
    }

    property int tickCount: 0
    Timer {
        id: probeTicks
        interval: 20
        repeat: true
        running: false
        onTriggered: window.tickCount++
    }
    Connections {
        target: library
        enabled: probeTicks.running
        function onBusyChanged() {
            if (library.busy) return
            probeTicks.stop()
            console.log("PROBE ticks-during-import:", window.tickCount,
                        "| status:", library.status_line,
                        "| books:", library.count)
            Qt.callLater(Qt.quit)
        }
    }

    FolderDialog {
        id: folderDialog
        title: "Choose a folder of books to import"
        onAccepted: {
            // FolderDialog yields a file:// URL; the importer wants a path.
            library.importDirectory(selectedFolder.toString().replace(/^file:\/\//, ""))
        }
    }

    // Exists only to receive focus: "nothing in particular" needs an actual
    // item to give `forceActiveFocus()` to.
    Item { id: focusSink }

    // Library-wide keyboard navigation. Disabled outright while the reader is
    // open — it has its own keys, and arrows there turn pages — and disabled
    // while a modal dialog is up, so a shortcut cannot act on a book the
    // dialog has already covered.
    //
    // "s" and "l" are plain letters, so unlike the grid's own key handling
    // (which only ever sees a key when the grid itself has focus) these fire
    // no matter what has focus. Typing "shape up" into the search field must
    // not jump focus to the sidebar on the "s" — hence the explicit guard on
    // the search field's own focus, not just the dialog's.
    Shortcut {
        sequence: "S"
        context: Qt.WindowShortcut
        enabled: window.globalShortcutsAllowed
        onActivated: window.pressS()
    }

    Shortcut {
        sequence: "L"
        context: Qt.WindowShortcut
        enabled: window.globalShortcutsAllowed
        onActivated: window.pressL()
    }

    Shortcut {
        sequence: "Ctrl+F"
        context: Qt.WindowShortcut
        enabled: window.librarySafe
        onActivated: window.pressCtrlF()
    }

    // Header: taller, flat, separated by a single hairline. No toolbar
    // gradient, no drop shadow.
    header: Rectangle {
        implicitHeight: Theme.headerHeight
        color: Theme.background

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.pad
            anchors.rightMargin: Theme.pad
            spacing: Theme.gap

            BrandMark {
                glyphSize: 22
                // Reading is still the app, so its mark stays; the book's
                // title takes the place of the name beside it.
                wordmark: !readerLoader.active
            }

            Label {
                visible: readerLoader.active
                text: readerLoader.bookTitle
                font.pixelSize: 19
                font.bold: true
                color: Theme.text
                elide: Text.ElideRight
                Layout.maximumWidth: 520
            }

            Item { Layout.fillWidth: true }

            Label {
                text: library.status_line
                color: Theme.muted
                font.pixelSize: 12
                elide: Text.ElideRight
                Layout.maximumWidth: 380
                visible: text !== ""
            }

            BusyIndicator {
                running: library.busy
                visible: library.busy
                implicitWidth: 20
                implicitHeight: 20
            }

            // Leaving the book sits with the window's other controls rather
            // than beside its title. Named rather than an ×: in a window with
            // no titlebar of its own, an × at the top right is the one thing
            // that closes the app — and the assistant panel's × already means
            // "close this panel", which is a different thing again.
            FlatButton {
                text: "← Library"
                tooltip: "Close the book and go back to the library"
                visible: readerLoader.active
                onClicked: readerLoader.close()
            }

            FlatButton {
                // system → dark → light
                text: themeModel.mode === "system" ? "◐" : (themeModel.dark ? "☾" : "☀")
                tooltip: "Theme: " + themeModel.mode
                onClicked: themeModel.cycleMode()
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            height: 1
            color: Theme.border
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        visible: !readerLoader.active

        Sidebar {
            id: sidebarView
            Layout.preferredWidth: Theme.sidebarWidth
            Layout.fillHeight: true
            model: sidebarData
            busy: library.busy
            noteCount: notesModel.count
            wishCount: wishlistModel.count_wanted
            canAsk: aiSettings.can.ask_library === true
            onNewShelfRequested: shelfDialog.show(0)
            onEditRequested: (filter, name) => {
                if (filter.startsWith("shelf:")) {
                    shelfDialog.show(parseInt(filter.slice(6)))
                    return
                }
                renameDialog.filter = filter
                renameDialog.heading = filter.startsWith("tag:") ? "Tag" : "Category"
                renameDialog.hint = "A name that is already in use merges the two. "
                    + "Deleting it leaves its books in the library."
                renameDialog.show(name)
            }
            onBookDropped: (filter, bookId) => window.reportSidebar(sidebarData.assignBook(filter, bookId))
            onFilterPicked: (filter) => {
                window.showingDetails = false
                if (filter === "notes") {
                    notesModel.book_id = 0
                    notesModel.reload()
                } else if (filter === "settings") {
                    // Nothing to prime; the page reads library state directly.
                } else if (filter === "home") {
                    library.setFilterAndReload("all")
                } else {
                    library.setFilterAndReload(filter)
                }
            }
            onSearched: (query) => {
                window.showingDetails = false
                // Neither of these is a list, so a search needs one to show in.
                if (window.showingNotes || window.showingSettings || window.showingHome
                    || window.showingWishlist || window.showingAsk) sidebarView.current = "all"
                library.setSearchAndReload(query)
            }
            onImportRequested: folderDialog.open()
            onEscaped: window.clearLibraryFocus()
            onRightPressed: window.pressL()
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ColumnLayout {
                anchors.fill: parent
                spacing: 0
                visible: window.showingBooks

                QueueHelp {
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.pad + 4
                    Layout.rightMargin: Theme.pad + 4
                    Layout.topMargin: Theme.pad + 4
                    visible: window.showingQueue
                    count: library.count
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    GridView {
                        id: grid
                        anchors.fill: parent
                        anchors.margins: Theme.pad + 4
                        visible: library.count > 0
                        cellWidth: 196 + Theme.gridGap
                        cellHeight: Math.round(196 * Theme.coverRatio) + 106 + Theme.gridGap
                        clip: true
                        model: library
                        ScrollBar.vertical: ScrollBar {}
                        // A card being dragged and the view being flicked are
                        // the same gesture; the view yields for the duration.
                        interactive: !window.queueDragging
                        activeFocusOnTab: true

                        // Left/Right/Up/Down move `currentIndex` for free —
                        // GridView already walks its own geometry for that.
                        Keys.onPressed: (event) => window.bookGridKey(event)

                        // Reordering moves rows rather than resetting the
                        // model, so the books left behind can slide into their
                        // new places instead of blinking into them.
                        move: Transition {
                            NumberAnimation { properties: "x,y"; duration: 160; easing.type: Easing.OutQuad }
                        }
                        moveDisplaced: Transition {
                            NumberAnimation { properties: "x,y"; duration: 160; easing.type: Easing.OutQuad }
                        }

                        // The cell holds the place in the grid; the card is
                        // what leaves it. Keeping them separate is what lets a
                        // dragged card float above a grid that reflows beneath.
                        delegate: Item {
                            id: cell
                            required property var model
                            required property int index
                            readonly property Item card: cardItem

                            width: grid.cellWidth - Theme.gridGap
                            height: grid.cellHeight - Theme.gridGap

                            DropArea {
                                anchors.fill: parent
                                enabled: window.showingQueue
                                // Reorder as the card passes over, not on
                                // release: the grid then shows the order you
                                // are about to get while you are still holding
                                // the book.
                                onEntered: (event) => {
                                    var from = event.source.cellIndex
                                    if (from !== undefined && from !== cell.index)
                                        library.moveQueued(from, cell.index)
                                }
                            }

                            BookCard {
                                id: cardItem
                                property int cellIndex: cell.index

                                width: cell.width
                                height: cell.height
                                anchors.horizontalCenter: parent.horizontalCenter
                                anchors.verticalCenter: parent.verticalCenter

                                bookTitle: cell.model.title
                                bookAuthor: cell.model.author
                                readProgress: cell.model.progress
                                bookFormat: cell.model.format
                                cover: cell.model.coverUrl
                                favorite: cell.model.isFavorite
                                queued: cell.model.isQueued
                                queuePosition: window.showingQueue ? cell.index + 1 : 0
                                textQuality: cell.model.textQuality
                                focused: grid.activeFocus && cell.index === grid.currentIndex

                                readonly property bool held:
                                    dragHandler.active || window.probeDragBookId === cell.model.bookId

                                z: held ? 2 : 0
                                opacity: held ? 0.9 : 1
                                scale: held ? 1.03 : 1
                                Behavior on scale { NumberAnimation { duration: 90 } }

                                Drag.active: cardItem.held
                                Drag.source: cardItem
                                Drag.hotSpot.x: width / 2
                                Drag.hotSpot.y: height / 2

                                DragHandler {
                                    id: dragHandler
                                    enabled: window.showingQueue
                                    target: cardItem
                                    cursorShape: Qt.ClosedHandCursor
                                    onActiveChanged: window.queueDragging = active
                                }

                                // Everywhere but the queue, dragging a book
                                // means filing it: onto a category or a tag.
                                DragHandler {
                                    enabled: !window.showingQueue
                                    target: null
                                    onActiveChanged: {
                                        window.queueDragging = active
                                        if (!active) window.dropBook()
                                    }
                                    onCentroidChanged: if (active) window.carryBook(
                                        cell.model.bookId, cell.model.title, centroid.scenePosition)
                                }

                                // While dragged, the card belongs to the view
                                // rather than to its cell, so the cell can be
                                // moved out from under it without dragging the
                                // card along with it.
                                states: State {
                                    when: cardItem.held
                                    ParentChange { target: cardItem; parent: grid.contentItem }
                                    AnchorChanges {
                                        target: cardItem
                                        anchors.horizontalCenter: undefined
                                        anchors.verticalCenter: undefined
                                    }
                                }

                                onOpened: readerLoader.open(cell.model.bookId)
                                onFavoriteToggled: window.toggleFavoriteAndRefreshSidebar(cell.model.bookId)
                                onQueueToggled: window.toggleQueuedAndRefreshSidebar(cell.model.bookId)
                                onDeleteRequested: window.requestDeleteBook(cell.model.bookId, cell.model.title)
                                onDetailsRequested: window.openDetails(cell.model.bookId)
                            }
                        }
                    }

                    ColumnLayout {
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 40, 380)
                        spacing: Theme.gap
                        visible: library.count === 0 && !library.busy

                        Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            color: Theme.muted
                            font.pixelSize: 13
                            text: library.search !== ""
                                ? "Nothing matches \u201c" + library.search + "\u201d."
                                : library.filter === "all"
                                  ? "No books yet.\nUse Import books in the sidebar to add a folder."
                                  : "Nothing here yet."
                        }
                    }
                }
            }

            // Not kept behind the reader, where every page turn would read the
            // figures again. It stays behind a book's page, to come back to
            // the same place.
            Loader {
                id: homeLoader
                anchors.fill: parent
                active: window.showingHome && !readerLoader.active
                visible: !window.showingDetails
                source: "HomeView.qml"
                onLoaded: { item.stats = readingStats; item.reload() }
                Connections {
                    target: homeLoader.item
                    function onBookPicked(bookId) { window.openDetails(bookId) }
                    function onBookOpened(bookId) { readerLoader.open(bookId) }
                    function onFavoriteToggled(bookId) { window.toggleFavoriteAndRefreshSidebar(bookId) }
                    function onQueueToggled(bookId) { window.toggleQueuedAndRefreshSidebar(bookId) }
                    function onDeleteRequested(bookId, title) { window.requestDeleteBook(bookId, title) }
                    function onKeyPressed(event) { window.bookGridKey(event) }
                }
                Connections {
                    target: library
                    enabled: homeLoader.item !== null
                    function onModelReset() { homeLoader.item.reload() }
                }
            }

            WishlistView {
                anchors.fill: parent
                visible: window.showingWishlist && !window.showingDetails
                wishlist: wishlistModel
                onBookPicked: (bookId) => window.openDetails(bookId)
            }

            AskView {
                anchors.fill: parent
                visible: window.showingAsk && !window.showingDetails
                librarian: librarian
                onBookPicked: (bookId) => window.openDetails(bookId)
            }

            NotesView {
                anchors.fill: parent
                visible: window.showingNotes && !window.showingDetails
                model: notesModel
                onOpenBook: (bookId, cfi) => readerLoader.open(bookId, cfi)
            }

            DetailsView {
                id: detailsView
                anchors.fill: parent
                visible: window.showingDetails
                details: bookDetails
                online: online
                ai: aiSettings
                librarian: librarian
                onBookPicked: (bookId) => window.openDetails(bookId)
                onCloseRequested: window.closeDetails()
                onReadRequested: (bookId) => readerLoader.open(bookId)
                onFavoriteToggled: (bookId) => window.toggleFavoriteAndRefreshSidebar(bookId)
                onQueueToggled: (bookId) => window.toggleQueuedAndRefreshSidebar(bookId)
                onDeleteRequested: (bookId, title) => window.requestDeleteBook(bookId, title)
                onFilterPicked: (filter) => sidebarView.pick(filter)
            }

            // Built when first opened, and torn down when left, like the
            // reader loader below.
            Loader {
                anchors.fill: parent
                active: window.showingSettings && !window.showingDetails
                visible: active
                source: "SettingsView.qml"
                onLoaded: { item.library = library; item.online = online; item.devices = deviceServer; item.ai = aiSettings }
            }
        }
    }

    ShelfDialog {
        id: shelfDialog
        model: sidebarData
        categories: sidebarView.categoryEntries
        tags: sidebarView.tagEntries
        onSaved: (shelfId) => { window.reportSidebar(""); sidebarView.pick("shelf:" + shelfId) }
        onRemoved: (shelfId) => {
            window.reportSidebar(sidebarData.removeEntry("shelf:" + shelfId))
            if (sidebarView.current === "shelf:" + shelfId) sidebarView.pick("all")
        }
    }

    NameDialog {
        id: renameDialog
        property string filter: ""
        removable: true
        onSaved: (name) => window.reportSidebar(sidebarData.renameEntry(filter, name))
        onRemoveRequested: {
            var gone = renameDialog.filter
            window.reportSidebar(sidebarData.removeEntry(gone))
            if (sidebarView.current === gone) sidebarView.pick("all")
        }
    }

    // What follows the pointer while a book is dragged to the sidebar. The card
    // itself cannot leave: the grid clips it at its own edge.
    Rectangle {
        id: dragProxy
        property int bookId: -1
        property string title: ""
        parent: Overlay.overlay
        visible: Drag.active
        width: Math.min(proxyLabel.implicitWidth + 24, 240)
        height: 30
        radius: Theme.radius
        color: Theme.surface
        border.width: 1
        border.color: Theme.accent
        Drag.hotSpot.x: 8
        Drag.hotSpot.y: 8
        Drag.source: dragProxy
        Label {
            id: proxyLabel
            anchors { fill: parent; leftMargin: 12; rightMargin: 12 }
            verticalAlignment: Text.AlignVCenter
            text: dragProxy.title
            color: Theme.text
            elide: Text.ElideRight
            font.pixelSize: 12
        }
    }

    function carryBook(bookId, title, scenePoint) {
        dragProxy.bookId = bookId
        dragProxy.title = title
        dragProxy.x = scenePoint.x - 8
        dragProxy.y = scenePoint.y - 8
        dragProxy.Drag.active = true
    }

    function dropBook() {
        dragProxy.Drag.drop()
        dragProxy.Drag.active = false
    }

    ConfirmDialog {
        id: confirmDelete
        property int pendingId: -1
        confirmText: "Remove"
        onConfirmed: {
            library.deleteBook(confirmDelete.pendingId)
            if (bookDetails.book_id === confirmDelete.pendingId) window.closeDetails()
            sidebarData.reload()
            notesModel.reload()
        }
    }

    Loader {
        id: readerLoader
        anchors.fill: parent
        active: false
        visible: active

        property int bookId: -1
        property string bookTitle: ""

        property string startCfi: ""

        // `cfi` is optional: empty opens where the reader left off, and a
        // highlight or note passes its own anchor so the book opens on the
        // passage that was clicked.
        function open(id, cfi) {
            bookId = id
            startCfi = cfi || ""
            bookTitle = library.titleFor(id)
            source = "Reader.qml"
            active = true
        }

        function close() {
            active = false
            source = ""
            window.refresh()
        }

        onLoaded: {
            item.library = library
            item.notes = notesModel
            item.ai = aiSettings
            item.bookId = readerLoader.bookId
            item.startCfi = readerLoader.startCfi
            item.closeRequested.connect(readerLoader.close)
            item.load()
        }
    }
}
