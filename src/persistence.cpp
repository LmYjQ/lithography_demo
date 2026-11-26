#include "persistence.hpp"

#include <cstdlib>
#include <stdexcept>

namespace demo {
namespace {

void check(int code, sqlite3* database, const std::string& operation) {
    if (code != SQLITE_OK && code != SQLITE_DONE && code != SQLITE_ROW) {
        throw std::runtime_error(operation + ": " + sqlite3_errmsg(database));
    }
}

StepState parseStepState(const std::string& value) {
    if (value == "PENDING") return StepState::Pending;
    if (value == "RUNNING") return StepState::Running;
    if (value == "COMPLETED") return StepState::Completed;
    if (value == "FAILED") return StepState::Failed;
    throw std::runtime_error("Unknown persisted step state: " + value);
}

}  // 匿名命名空间结束

Persistence::Persistence(const std::string& path) {
    check(sqlite3_open(path.c_str(), &database_), database_, "open database");
    execute("PRAGMA journal_mode=WAL");
    execute("CREATE TABLE IF NOT EXISTS checkpoints ("
            "job_id TEXT NOT NULL, step_id TEXT NOT NULL, state TEXT NOT NULL, "
            "started_at_ms INTEGER NOT NULL, clock_ms INTEGER NOT NULL, "
            "PRIMARY KEY(job_id, step_id))");
    execute("CREATE TABLE IF NOT EXISTS events ("
            "sequence INTEGER PRIMARY KEY AUTOINCREMENT, job_id TEXT NOT NULL, "
            "timestamp_ms INTEGER NOT NULL, category TEXT NOT NULL, "
            "subject TEXT NOT NULL, message TEXT NOT NULL)");
    execute("CREATE TABLE IF NOT EXISTS inspection_frames ("
            "job_id TEXT NOT NULL, frame_id TEXT NOT NULL, region_id TEXT NOT NULL, "
            "sequence INTEGER NOT NULL, width INTEGER NOT NULL, height INTEGER NOT NULL, "
            "checksum TEXT NOT NULL, PRIMARY KEY(job_id, frame_id))");
    execute("CREATE TABLE IF NOT EXISTS inspection_defects ("
            "job_id TEXT NOT NULL, defect_id TEXT NOT NULL, region_id TEXT NOT NULL, "
            "frame_id TEXT NOT NULL, pixel_x INTEGER NOT NULL, pixel_y INTEGER NOT NULL, "
            "confidence REAL NOT NULL, size_nm REAL NOT NULL, PRIMARY KEY(job_id, defect_id))");
    execute("CREATE TABLE IF NOT EXISTS inspection_runs ("
            "job_id TEXT PRIMARY KEY, seed TEXT NOT NULL)");
}

Persistence::~Persistence() {
    if (database_ != nullptr) sqlite3_close(database_);
}

void Persistence::execute(const std::string& sql) const {
    char* error = nullptr;
    const int code = sqlite3_exec(database_, sql.c_str(), nullptr, nullptr, &error);
    if (code != SQLITE_OK) {
        const std::string message = error == nullptr ? "unknown sqlite error" : error;
        sqlite3_free(error);
        throw std::runtime_error(message);
    }
}

void Persistence::resetJob(const std::string& jobId) {
    sqlite3_stmt* statement = nullptr;
    const char* sql = "DELETE FROM checkpoints WHERE job_id=?1";
    check(sqlite3_prepare_v2(database_, sql, -1, &statement, nullptr), database_, "prepare reset checkpoints");
    sqlite3_bind_text(statement, 1, jobId.c_str(), -1, SQLITE_TRANSIENT);
    check(sqlite3_step(statement), database_, "reset checkpoints");
    sqlite3_finalize(statement);

    sql = "DELETE FROM events WHERE job_id=?1";
    check(sqlite3_prepare_v2(database_, sql, -1, &statement, nullptr), database_, "prepare reset events");
    sqlite3_bind_text(statement, 1, jobId.c_str(), -1, SQLITE_TRANSIENT);
    check(sqlite3_step(statement), database_, "reset events");
    sqlite3_finalize(statement);

    for (const char* table : {"inspection_frames", "inspection_defects", "inspection_runs"}) {
        const std::string deleteSql = std::string("DELETE FROM ") + table + " WHERE job_id=?1";
        check(sqlite3_prepare_v2(database_, deleteSql.c_str(), -1, &statement, nullptr),
              database_, "prepare reset inspection data");
        sqlite3_bind_text(statement, 1, jobId.c_str(), -1, SQLITE_TRANSIENT);
        check(sqlite3_step(statement), database_, "reset inspection data");
        sqlite3_finalize(statement);
    }
}

void Persistence::saveCheckpoint(const std::string& jobId, int clockMs,
                                 const std::map<std::string, StepState>& states,
                                 const std::map<std::string, int>& startedAt) {
    execute("BEGIN IMMEDIATE");
    try {
        const char* sql = "INSERT INTO checkpoints(job_id,step_id,state,started_at_ms,clock_ms) "
            "VALUES(?1,?2,?3,?4,?5) ON CONFLICT(job_id,step_id) DO UPDATE SET "
            "state=excluded.state,started_at_ms=excluded.started_at_ms,clock_ms=excluded.clock_ms";
        for (const auto& [stepId, state] : states) {
            sqlite3_stmt* statement = nullptr;
            check(sqlite3_prepare_v2(database_, sql, -1, &statement, nullptr), database_, "prepare checkpoint");
            sqlite3_bind_text(statement, 1, jobId.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(statement, 2, stepId.c_str(), -1, SQLITE_TRANSIENT);
            const auto stateText = toString(state);
            sqlite3_bind_text(statement, 3, stateText.c_str(), -1, SQLITE_TRANSIENT);
            const auto started = startedAt.contains(stepId) ? startedAt.at(stepId) : 0;
            sqlite3_bind_int(statement, 4, started);
            sqlite3_bind_int(statement, 5, clockMs);
            check(sqlite3_step(statement), database_, "save checkpoint");
            sqlite3_finalize(statement);
        }
        execute("COMMIT");
    } catch (...) {
        execute("ROLLBACK");
        throw;
    }
}

Checkpoint Persistence::loadCheckpoint(const std::string& jobId) const {
    Checkpoint checkpoint;
    sqlite3_stmt* statement = nullptr;
    const char* sql = "SELECT step_id,state,started_at_ms,clock_ms FROM checkpoints WHERE job_id=?1";
    check(sqlite3_prepare_v2(database_, sql, -1, &statement, nullptr), database_, "prepare load checkpoint");
    sqlite3_bind_text(statement, 1, jobId.c_str(), -1, SQLITE_TRANSIENT);
    while (sqlite3_step(statement) == SQLITE_ROW) {
        const auto stepId = reinterpret_cast<const char*>(sqlite3_column_text(statement, 0));
        const auto state = reinterpret_cast<const char*>(sqlite3_column_text(statement, 1));
        checkpoint.steps[stepId] = {parseStepState(state), sqlite3_column_int(statement, 2)};
        checkpoint.clockMs = sqlite3_column_int(statement, 3);
    }
    sqlite3_finalize(statement);
    return checkpoint;
}

void Persistence::appendEvent(const std::string& jobId, const Event& event) {
    sqlite3_stmt* statement = nullptr;
    const char* sql = "INSERT INTO events(job_id,timestamp_ms,category,subject,message) VALUES(?1,?2,?3,?4,?5)";
    check(sqlite3_prepare_v2(database_, sql, -1, &statement, nullptr), database_, "prepare event");
    sqlite3_bind_text(statement, 1, jobId.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(statement, 2, event.timestampMs);
    sqlite3_bind_text(statement, 3, event.category.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 4, event.subject.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 5, event.message.c_str(), -1, SQLITE_TRANSIENT);
    check(sqlite3_step(statement), database_, "append event");
    sqlite3_finalize(statement);
}

std::vector<Event> Persistence::loadEvents(const std::string& jobId) const {
    std::vector<Event> events;
    sqlite3_stmt* statement = nullptr;
    const char* sql = "SELECT timestamp_ms,category,subject,message FROM events WHERE job_id=?1 ORDER BY sequence";
    check(sqlite3_prepare_v2(database_, sql, -1, &statement, nullptr), database_, "prepare load events");
    sqlite3_bind_text(statement, 1, jobId.c_str(), -1, SQLITE_TRANSIENT);
    while (sqlite3_step(statement) == SQLITE_ROW) {
        events.push_back({sqlite3_column_int(statement, 0),
            reinterpret_cast<const char*>(sqlite3_column_text(statement, 1)),
            reinterpret_cast<const char*>(sqlite3_column_text(statement, 2)),
            reinterpret_cast<const char*>(sqlite3_column_text(statement, 3))});
    }
    sqlite3_finalize(statement);
    return events;
}

void Persistence::saveInspectionData(const std::string& jobId, const InspectionData& data) {
    execute("BEGIN IMMEDIATE");
    try {
        sqlite3_stmt* statement = nullptr;
        const char* runSql = "INSERT OR REPLACE INTO inspection_runs(job_id,seed) VALUES(?1,?2)";
        check(sqlite3_prepare_v2(database_, runSql, -1, &statement, nullptr), database_, "prepare inspection run");
        const auto seed = std::to_string(data.seed);
        sqlite3_bind_text(statement, 1, jobId.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(statement, 2, seed.c_str(), -1, SQLITE_TRANSIENT);
        check(sqlite3_step(statement), database_, "save inspection run");
        sqlite3_finalize(statement);

        const char* frameSql = "INSERT OR REPLACE INTO inspection_frames"
            "(job_id,frame_id,region_id,sequence,width,height,checksum) VALUES(?1,?2,?3,?4,?5,?6,?7)";
        for (const auto& frame : data.frames) {
            check(sqlite3_prepare_v2(database_, frameSql, -1, &statement, nullptr), database_, "prepare frame");
            const auto checksum = std::to_string(frame.checksum);
            sqlite3_bind_text(statement, 1, jobId.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(statement, 2, frame.frameId.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(statement, 3, frame.regionId.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(statement, 4, frame.sequence);
            sqlite3_bind_int(statement, 5, frame.width);
            sqlite3_bind_int(statement, 6, frame.height);
            sqlite3_bind_text(statement, 7, checksum.c_str(), -1, SQLITE_TRANSIENT);
            check(sqlite3_step(statement), database_, "save frame");
            sqlite3_finalize(statement);
        }

        const char* defectSql = "INSERT OR REPLACE INTO inspection_defects"
            "(job_id,defect_id,region_id,frame_id,pixel_x,pixel_y,confidence,size_nm) "
            "VALUES(?1,?2,?3,?4,?5,?6,?7,?8)";
        for (const auto& defect : data.defects) {
            check(sqlite3_prepare_v2(database_, defectSql, -1, &statement, nullptr), database_, "prepare defect");
            sqlite3_bind_text(statement, 1, jobId.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(statement, 2, defect.defectId.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(statement, 3, defect.regionId.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(statement, 4, defect.frameId.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(statement, 5, defect.pixelX);
            sqlite3_bind_int(statement, 6, defect.pixelY);
            sqlite3_bind_double(statement, 7, defect.confidence);
            sqlite3_bind_double(statement, 8, defect.sizeNm);
            check(sqlite3_step(statement), database_, "save defect");
            sqlite3_finalize(statement);
        }
        execute("COMMIT");
    } catch (...) {
        execute("ROLLBACK");
        throw;
    }
}

InspectionData Persistence::loadInspectionData(const std::string& jobId) const {
    InspectionData data;
    sqlite3_stmt* statement = nullptr;
    const char* seedSql = "SELECT seed FROM inspection_runs WHERE job_id=?1";
    check(sqlite3_prepare_v2(database_, seedSql, -1, &statement, nullptr), database_, "prepare load seed");
    sqlite3_bind_text(statement, 1, jobId.c_str(), -1, SQLITE_TRANSIENT);
    if (sqlite3_step(statement) == SQLITE_ROW) {
        data.seed = std::strtoull(reinterpret_cast<const char*>(sqlite3_column_text(statement, 0)), nullptr, 10);
    }
    sqlite3_finalize(statement);

    const char* frameSql = "SELECT frame_id,region_id,sequence,width,height,checksum FROM inspection_frames "
                           "WHERE job_id=?1 ORDER BY region_id,sequence";
    check(sqlite3_prepare_v2(database_, frameSql, -1, &statement, nullptr), database_, "prepare load frames");
    sqlite3_bind_text(statement, 1, jobId.c_str(), -1, SQLITE_TRANSIENT);
    while (sqlite3_step(statement) == SQLITE_ROW) {
        data.frames.push_back({reinterpret_cast<const char*>(sqlite3_column_text(statement, 0)),
            reinterpret_cast<const char*>(sqlite3_column_text(statement, 1)), sqlite3_column_int(statement, 2),
            sqlite3_column_int(statement, 3), sqlite3_column_int(statement, 4),
            std::strtoull(reinterpret_cast<const char*>(sqlite3_column_text(statement, 5)), nullptr, 10)});
    }
    sqlite3_finalize(statement);

    const char* defectSql = "SELECT defect_id,region_id,frame_id,pixel_x,pixel_y,confidence,size_nm "
                            "FROM inspection_defects WHERE job_id=?1 ORDER BY defect_id";
    check(sqlite3_prepare_v2(database_, defectSql, -1, &statement, nullptr), database_, "prepare load defects");
    sqlite3_bind_text(statement, 1, jobId.c_str(), -1, SQLITE_TRANSIENT);
    while (sqlite3_step(statement) == SQLITE_ROW) {
        data.defects.push_back({reinterpret_cast<const char*>(sqlite3_column_text(statement, 0)),
            reinterpret_cast<const char*>(sqlite3_column_text(statement, 1)),
            reinterpret_cast<const char*>(sqlite3_column_text(statement, 2)), sqlite3_column_int(statement, 3),
            sqlite3_column_int(statement, 4), sqlite3_column_double(statement, 5), sqlite3_column_double(statement, 6)});
    }
    sqlite3_finalize(statement);
    return data;
}

}  // demo 命名空间结束
