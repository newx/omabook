-- Reading devices. SPEC §5.18.

-- KOReader's name for a file: an MD5 of a few samples of it. Worked out the
-- first time a device asks, so a library nobody syncs never pays for it.
ALTER TABLE books ADD COLUMN koreader_digest TEXT;
CREATE INDEX idx_books_koreader_digest ON books(koreader_digest);

-- The last position each document was left at by a device, in the device's own
-- terms. Kept beside reading_progress because KOReader's pointer means nothing
-- here, and can only be handed back to another KOReader. A document that is not
-- in the library is kept too: two devices can still share it.
CREATE TABLE device_progress (
    document   TEXT PRIMARY KEY,
    progress   TEXT NOT NULL,
    percentage REAL NOT NULL,
    device     TEXT NOT NULL,
    device_id  TEXT NOT NULL,
    updated_at TEXT NOT NULL
);
