#include "database/schema_manager.hpp"

namespace log_analyzer::database {

void SchemaManager::initialize_schema(SqliteDatabase& db) {
    db.with_writer([](SqliteConnection& conn) {
        SqliteTransaction tx(conn, true);

        conn.execute(R"SQL(
            CREATE TABLE IF NOT EXISTS processing_jobs (
                job_id TEXT PRIMARY KEY,
                upload_id TEXT NOT NULL,
                original_filename TEXT NOT NULL,
                file_size_bytes INTEGER NOT NULL,
                status TEXT NOT NULL CHECK(status IN ('PENDING', 'PROCESSING', 'COMPLETED', 'FAILED')),
                total_lines INTEGER NOT NULL DEFAULT 0,
                parsed_lines INTEGER NOT NULL DEFAULT 0,
                malformed_lines INTEGER NOT NULL DEFAULT 0,
                unrecognized_lines INTEGER NOT NULL DEFAULT 0,
                error_message TEXT,
                created_at TEXT NOT NULL,
                started_at TEXT,
                completed_at TEXT
            );
        )SQL");

        conn.execute(R"SQL(
            CREATE TABLE IF NOT EXISTS log_records (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                job_id TEXT NOT NULL REFERENCES processing_jobs(job_id) ON DELETE CASCADE,
                line_number INTEGER NOT NULL,
                source_format TEXT NOT NULL,
                is_malformed INTEGER NOT NULL DEFAULT 0,
                timestamp_raw TEXT,
                timestamp_iso TEXT,
                timestamp_sort TEXT,
                hour_bucket TEXT,
                hostname TEXT NOT NULL,
                process_name TEXT NOT NULL,
                pid INTEGER,
                severity TEXT NOT NULL,
                event_type TEXT NOT NULL,
                username TEXT,
                source_ip TEXT,
                source_port INTEGER,
                message TEXT NOT NULL,
                raw_line TEXT NOT NULL
            );
        )SQL");

        conn.execute(
            "CREATE INDEX IF NOT EXISTS idx_log_records_job_line ON log_records(job_id, line_number);");
        conn.execute(
            "CREATE INDEX IF NOT EXISTS idx_log_records_severity ON log_records(severity);");
        conn.execute(
            "CREATE INDEX IF NOT EXISTS idx_log_records_event_type ON log_records(event_type);");
        conn.execute(
            "CREATE INDEX IF NOT EXISTS idx_log_records_job_severity ON log_records(job_id, severity);");
        conn.execute(
            "CREATE INDEX IF NOT EXISTS idx_log_records_ts_sort ON log_records(timestamp_sort);");
        conn.execute(
            "CREATE INDEX IF NOT EXISTS idx_log_records_hour_bucket ON log_records(hour_bucket);");
        conn.execute(
            "CREATE INDEX IF NOT EXISTS idx_log_records_process ON log_records(process_name);");
        conn.execute(
            "CREATE INDEX IF NOT EXISTS idx_log_records_source_ip ON log_records(source_ip);");

        conn.execute("PRAGMA user_version = 1;");
        tx.commit();
    });
}

} // namespace log_analyzer::database
