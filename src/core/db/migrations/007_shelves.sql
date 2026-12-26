-- Shelves. SPEC §5.15.
--
-- One table for both kinds. A shelf with no rule holds the books listed in
-- shelf_items; a shelf with one holds whatever matches it when asked, so there
-- is nothing stored to go stale and nothing to recompute when a book changes.
CREATE TABLE shelves (
    id         INTEGER PRIMARY KEY,
    name       TEXT NOT NULL UNIQUE COLLATE NOCASE,
    rule       TEXT,               -- json, see ShelfRule; NULL = filled by hand
    created_at TEXT NOT NULL
);

CREATE TABLE shelf_items (
    shelf_id INTEGER NOT NULL REFERENCES shelves(id) ON DELETE CASCADE,
    book_id  INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
    position INTEGER NOT NULL,
    PRIMARY KEY (shelf_id, book_id)
);
CREATE INDEX idx_shelf_items_book ON shelf_items(book_id);
