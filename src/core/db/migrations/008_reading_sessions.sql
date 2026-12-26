-- Time spent reading. SPEC §5.16.
--
-- `day` is the reader's own calendar day, stored rather than derived: the
-- timestamps are UTC, and an evening's reading should not move to tomorrow
-- because of the time zone it is looked at from.
--
-- A deleted book leaves its hours behind. They were still read.
CREATE TABLE reading_sessions (
    id         INTEGER PRIMARY KEY,
    book_id    INTEGER REFERENCES books(id) ON DELETE SET NULL,
    day        TEXT NOT NULL,      -- YYYY-MM-DD, local
    started_at TEXT NOT NULL,
    ended_at   TEXT NOT NULL,
    seconds    INTEGER NOT NULL
);
CREATE INDEX idx_reading_sessions_day ON reading_sessions(day);
