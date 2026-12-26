-- Books wanted and not had yet. SPEC §5.17.
--
-- title_key is the main title as bare words, so that adding "Dune" twice, or
-- "Dune: Deluxe Edition" after "Dune", is recognised as the same wish.
CREATE TABLE wishlist (
    id          INTEGER PRIMARY KEY,
    title       TEXT NOT NULL,
    title_key   TEXT NOT NULL UNIQUE,
    author      TEXT NOT NULL DEFAULT '',
    isbn        TEXT NOT NULL DEFAULT '',
    note        TEXT NOT NULL DEFAULT '',
    book_id     INTEGER REFERENCES books(id) ON DELETE SET NULL,
    -- A book it was taken for and is not, so that it is not taken for it again.
    not_book_id INTEGER REFERENCES books(id) ON DELETE SET NULL,
    added_at    TEXT NOT NULL,
    acquired_at TEXT                -- NULL = still wanted
);
