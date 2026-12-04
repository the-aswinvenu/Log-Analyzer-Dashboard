#pragma once

#include "database/sqlite_connection.hpp"

namespace log_analyzer::database {

class SchemaManager {
public:
    static void initialize_schema(SqliteDatabase& db);
};

} // namespace log_analyzer::database
