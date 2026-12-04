#pragma once

#include "core/statistics.hpp"
#include "database/sqlite_connection.hpp"

#include <memory>

namespace log_analyzer::database {

class SqliteStatisticsRepository {
public:
    explicit SqliteStatisticsRepository(std::shared_ptr<SqliteDatabase> db);

    [[nodiscard]] core::LogStatistics compute(const core::StatisticsFilter& filter) const;

private:
    std::shared_ptr<SqliteDatabase> db_;
};

} // namespace log_analyzer::database
