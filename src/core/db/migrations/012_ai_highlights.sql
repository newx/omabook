-- Passages the model picked out (SPEC §5.8a). Apart from `notes`, which holds
-- only what a person put there: nothing here can overwrite or be mistaken for
-- that, and keeping one is copying it across.
CREATE TABLE ai_highlights (
    id      INTEGER PRIMARY KEY,
    book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
    -- The spine section of an EPUB or the page of a PDF, from zero.
    place   INTEGER NOT NULL,
    -- As the book has it. Also the anchor: it is found again by its words.
    quote   TEXT NOT NULL,
    note    TEXT NOT NULL
);
CREATE INDEX idx_ai_highlights_book ON ai_highlights(book_id, place);

-- What has been read, whether or not anything in it was worth marking, so
-- that no part is paid for twice.
CREATE TABLE ai_highlight_passes (
    book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
    part    INTEGER NOT NULL,
    PRIMARY KEY (book_id, part)
);
