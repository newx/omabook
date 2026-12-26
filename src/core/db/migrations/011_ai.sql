-- What the AI features keep (SPEC §5.6 to §5.8). 006 dropped an earlier set of
-- these tables; a library that never switches AI on just holds them empty.

-- A book's text in passages, for answering questions about it.
CREATE TABLE book_chunks (
    id      INTEGER PRIMARY KEY,
    book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
    -- Reading order, which is what keeps "what I have read" free of spoilers.
    ordinal INTEGER NOT NULL,
    text    TEXT NOT NULL,
    UNIQUE (book_id, ordinal)
);

-- Vectors find passages about a thing; words find the ones that name it.
CREATE VIRTUAL TABLE chunks_fts USING fts5(
    text,
    content='book_chunks',
    content_rowid='id',
    tokenize='unicode61 remove_diacritics 2'
);
CREATE TRIGGER chunks_fts_insert AFTER INSERT ON book_chunks BEGIN
    INSERT INTO chunks_fts(rowid, text) VALUES (new.id, new.text);
END;
CREATE TRIGGER chunks_fts_delete AFTER DELETE ON book_chunks BEGIN
    INSERT INTO chunks_fts(chunks_fts, rowid, text) VALUES ('delete', old.id, old.text);
END;

-- Little-endian floats, scaled to length one so that likeness is a dot
-- product. Vectors of two models cannot be compared, hence `model`.
CREATE TABLE chunk_embeddings (
    chunk_id INTEGER PRIMARY KEY REFERENCES book_chunks(id) ON DELETE CASCADE,
    model    TEXT NOT NULL,
    vector   BLOB NOT NULL
);
CREATE TABLE book_embeddings (
    book_id     INTEGER PRIMARY KEY REFERENCES books(id) ON DELETE CASCADE,
    model       TEXT NOT NULL,
    vector      BLOB NOT NULL,
    -- Of what was embedded, so that an edited book is noticed.
    source_hash TEXT NOT NULL
);

-- Paid for once.
CREATE TABLE chapter_summaries (
    book_id    INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE,
    chapter    TEXT NOT NULL,
    text       TEXT NOT NULL,
    model      TEXT NOT NULL,
    created_at TEXT NOT NULL,
    PRIMARY KEY (book_id, chapter)
);
