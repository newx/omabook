# OmaBooks

A book library and reader for Omarchy, built with Qt Quick and C++. Reads EPUB,
PDF, MOBI and AZW3, follows your system light/dark theme, and keeps your reading
position, highlights and notes as you go.

**The AI is optional and off.** One switch in Settings turns it on, each feature has
its own switch below that, and it runs on your own key - see *AI features* below.
The books, the database and the covers are
local, and out of the box it reaches the network for nothing at all. Three
things can, and all are off until you switch them on: AI, looking a book up online,
and sharing with your reading devices.

![The library, a grid of book covers](docs/screenshots/library.jpg)

## Install

Not yet in the Omarchy Package Repository, so it is built from source. A clone
is everything you need: the reader engine is vendored, so both paths just
build.

**As a system package** — the Omarchy way, and what you want on Arch:

```bash
git clone https://github.com/newx/omabook.git
cd omabook
./bin/install          # builds an Arch package and installs it
```

That asks for `sudo` once, at the end. Nothing in the build runs as root —
`makepkg` refuses to — but the finished package is installed with `pacman -U`,
which writes into `/usr`. In exchange, `pacman` knows what owns those files and
`pacman -R omabook` removes them cleanly.

**Into your home, with no root at all** — for another distribution, or a
machine where you would rather not touch `/usr`:

```bash
./bin/install-local    # ~/.local/bin, ~/.local/share
./bin/uninstall-local  # reverses it; your library is left alone
```

The two can coexist; the packaged install wins if both are present.

Then press `SUPER + SPACE` and type **OmaBooks**, or run `omabook`. Double
clicking an EPUB, MOBI or PDF opens it too.

`omabook --version` reports the branch, the revision, and the Qt it was built
against beside the Qt it is running on — worth having when a packaged install
and a `~/.local` one can sit on the same machine.

## Reading

Import a folder of books from the sidebar, or set a default folder in Settings
and import from there. Each book is read for its title, authors, description,
cover and subjects — EPUB metadata, MOBI/AZW3 headers, PDF info fields. Tags
are the subjects. The category is the folder a book sits in if you keep a
sorted library, otherwise it is worked out from the subjects and title offline,
with no model or lookup involved. Books with no signal at all stay
uncategorised rather than guessed.

| Action | How |
|---|---|
| Turn the page | the `‹` and `›` buttons, or `←`/`→`, `PageUp`/`PageDown`, `Space` |
| Highlight a passage | select text, then **Highlight** |
| Write a note | select text, then **Note** |
| Jump to a chapter | **Contents**, or `t` |
| Change text size, spacing, width, typeface or page colour | **Aa** |
| Leave the book | `Escape`, or **← Library** |

Reading position, highlights and notes are saved as you go. Books move from
unread to reading on first open, and to finished near the end.

**Highlights work in PDFs**, which is less ordinary than it sounds: the reader
engine cannot paint annotations into a fixed-layout book at all, so OmaBooks
draws them itself, anchored to the words rather than to a position in the
document — a PDF's text layer is rebuilt on every render, and positions do not
survive that.

The sidebar holds **All**, **Favorites**, **Reading**, **Reading queue**,
**Completed** and **Highlights & notes**, plus a row for every category and
tag. The reading queue is the one list ordered by hand: drag a cover onto
another to move it.

Every book has its own page, behind the *i* on its card. Edit its title,
authors, series and the rest there, file it under a category, add and remove
tags, mark it finished or set it aside, or archive it: an archived book leaves
every list but **Archived**, and loses nothing.

**Shelves** gather books across categories. One filled by hand takes whatever you
drag onto it; one filled by a rule (unread, rated four or more, added this month,
missing details) keeps itself up to date. The **+** beside *Shelves* makes one.

Drag a cover onto a shelf, category or tag in the sidebar to file it there. Right click
one to rename or delete it; renaming onto a name already in use merges the two.

With **Settings → Online book details** switched on, the page can also look the
book up in Open Library, and in Google Books if you give it a key: fill in the
blanks, replace everything, or take only the cover. Settings can do the same for
the whole library, from matches that leave no doubt.

Search is full text over title, authors, description, series and publisher,
matching as you type, so "mob" finds *Moby-Dick* before the word is finished.
Accents are folded, so "calculo" finds *Cálculo*. Punctuation never breaks it:
a stray quote or asterisk falls back to a substring match rather than erroring.

## Keybindings

The library is navigable without the mouse.

| Key | Where | Does |
|---|---|---|
| `s` | anywhere | Focus the sidebar |
| `l` | anywhere | Focus the book grid |
| `Ctrl+F` | anywhere | Focus the search field |
| `↑` `↓` | sidebar | Move between rows |
| `Enter` | sidebar | Open the focused row |
| `→` | sidebar | Cross to the books |
| `←` `→` `↑` `↓` | books | Move between covers |
| `←` | books, leftmost column | Cross back to the sidebar |
| `o`, `Enter` | books | Open the focused book |
| `f` | books | Favourite it |
| `q` | books | Put it in the reading queue |
| `i` | books | Open its page |
| `d`, `Delete` | books | Remove it, behind a confirmation |
| `Escape` | anywhere | Leave the search field, or close the book |

Crossing back to the sidebar lands on the row already selected, so going across
and back does not quietly change what you are looking at.

Single-letter keys do nothing while you are typing in the search field, so
looking for *Shape Up* does not send you to the sidebar on the first keystroke.

In a book, `←`/`→`, `PageUp`/`PageDown` and `Space` turn pages, `t`
opens the contents, `a` the assistant when AI is on, and `Escape` returns to the
library.

## Screens

### Reading queue

Drag a cover onto another to set the order. Each card carries its place, and
the order is saved as you drop it.

![The reading queue, each cover numbered with its place](docs/screenshots/reading-queue.jpg)

### Highlights and notes

Every highlight and note in the library, newest first, each one a way back into
the passage it came from.

![The highlights and notes page](docs/screenshots/highlights.jpg)

### Reader

foliate-js inside the window with the app's own chrome around it: page turns,
progress, the chapter you are in, and the way back to the library. Highlights
are painted over the text, in PDFs as well as EPUBs.

![The reader, with a book open and a passage highlighted](docs/screenshots/reader.jpg)

### Wishlist

Books you want and do not have. Import one and it is ticked off by itself: the
title, author and file name are compared here, and nothing is sent anywhere.

### Reading devices

**Settings → Reading devices** shares the library with your own network while the
window is open. KOReader and any other OPDS reader can browse, search and download
at `http://<this machine>:8642/opds`. KOReader's *Progress sync*, pointed at the
same address as a custom server, keeps its place in step with yours, both ways.
Settings shows the address and the password.

A Kobo's own built-in reader does not speak either; it needs KOReader installed.

### Home

Where the app opens: time read, days in a row and books finished in one row, the
books you are reading with the latest first, then minutes a day over the last
month and where the time went. Time counts between page turns, up to five minutes a page and only
while the window has focus, so a book left open does not count. It stays in the
local database like everything else.

![The Home page: reading time in one row, the books being read, and minutes a day](docs/screenshots/home.jpg)

### Settings

Where the library imports from, and a switch for each thing that can reach the
network, with a sentence saying what it sends.

![The settings page](docs/screenshots/settings.jpg)

`bin/screenshots` retakes most of the images on this page. It needs Wayland and
Hyprland: it launches each screen and crops the compositor's output to the window.
It photographs whatever library is in `HOME`. The ones here are public-domain books.

## AI features

**Settings → AI**. Switch it on, paste an [OpenRouter](https://openrouter.ai/keys)
key, and choose which features you want. The key is kept in a file of its own that
only you can read. Both models can be changed, and Settings shows what they cost.

Text from your books goes to OpenRouter when a feature needs it, and only then. Which
model hosts may keep it is a setting in your OpenRouter account.

- **Explain a selection.** Select text while reading and choose *Explain*, *Context*
  or *Define*.
- **Summaries** of the page or the chapter, in the assistant panel (`a`). Chapter
  summaries are kept.
- **Ask about a book.** By default it answers only from what you have read so far, so
  it cannot give the ending away.
- **Highlights by AI**: the passages worth noticing, marked as you go with a short note.
  Keep the ones you like. Off until you switch it on, because it sends chapters by itself.
- **Similar books** on every book's page, by what the books are about.
- **Ask your library**, in the sidebar. "What do I have on the history of science?"
  comes back as a short list with a reason for each, which you can keep as a shelf.
- **Suggest category and tags** for a book. You pick which to take.
- **Read aloud**, a page or on to the end of the book, turning the pages. The voice comes
  from OpenRouter, from a [Kokoro](https://github.com/remsky/Kokoro-FastAPI) server on your
  own computer, or from the desktop. The last two need no key, and nothing leaves the
  machine. Needs `qt6-multimedia` and `qt6-multimedia-ffmpeg`, or `qt6-speech` for the
  desktop voice.

A phrase explained while reading:

![A phrase in Moby-Dick selected and explained in the assistant panel](docs/screenshots/explain.jpg)

A question about the book, answered only from what has been read:

![Why does Ishmael go to sea? Answered from the first chapter](docs/screenshots/ask-book.jpg)

A question to the whole library:

![What do I have on the history of astronomy? Three books, with a reason for each](docs/screenshots/ask-library.jpg)

A book's own page, with suggested tags and similar books:

![The page of On Growth and Form, with suggested tags and similar books](docs/screenshots/book.jpg)

## Requirements

Qt 6 (`qt6-base`, `qt6-declarative`, `qt6-webengine`, `qt6-webchannel`,
`qt6-imageformats`, `qt6-svg`), `poppler` for PDF covers and text, and
`xdg-desktop-portal` with a backend. Reading aloud has optional ones, named above.

## Building

Qt 6 is the only build dependency. The reader engine, [foliate-js][], is
vendored verbatim in `assets/reader/foliate-js` at the commit recorded in
`assets/reader/foliate-js.version`, so there is nothing to fetch. It is never
patched in place — what omabook adds sits beside it in `reader.html`,
`js-polyfills.js` and `pdf-worker-shim.mjs` — which keeps an update to one
command:

```bash
./bin/vendor-foliate-js   # replaces the tree; the diff is upstream's
```

[foliate-js]: https://github.com/johnfactotum/foliate-js

```bash
./bin/build          # release build, into build/
./bin/build --debug  # faster to compile, slower to run
./bin/test           # the core test suite
```

The scripts exist to resolve one thing: Arch ships qmake as `qmake6` and other
distributions ship it as `qmake`.

The source is two directories. `src/core` holds the library, the import
pipeline and search, and knows nothing about QML at all; `src/app` is the Qt
Quick front end on top of it. That separation is enforced by the test build's
module list rather than by convention — see [CLAUDE.md](CLAUDE.md), which is
also where the conventions and the traps are written down.

If the package is installed, note that `/usr/share/omabook/reader` takes
precedence over the copy in your source tree, so a change to the reader needs a
reinstall — or point `OMABOOK_READER_DIR` at the checkout.

## History

[SPEC.md](SPEC.md) says what it is meant to be and records what changed in the
move; [TODO.md](TODO.md) tracks what is done and what is not.

## Acknowledgements

Reading is handled by [foliate-js](https://github.com/johnfactotum/foliate-js),
the engine behind the Foliate reader, which covers EPUB, MOBI, AZW3, FB2, CBZ
and PDF behind one API.

The build and house style follow
[omawrite](https://github.com/omacom-io/omawrite) by omacom-io / @dhh

## Author

Newton Ramos Garcia, [newx.sh](https://newx.sh) ·
[@newx](https://github.com/newx)

## License

MIT. See [LICENSE](LICENSE).
