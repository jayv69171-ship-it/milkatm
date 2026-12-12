#include "database.hpp"
#include "json_helpers.hpp"
#include <cstring>

PreparedStatement::PreparedStatement(MYSQL* mysql, const std::string& sql)
    : mysql_(mysql) {
    stmt_ = mysql_stmt_init(mysql_);
    if (!stmt_) {
        throw DbException("mysql_stmt_init failed", mysql_errno(mysql_));
    }
    if (mysql_stmt_prepare(stmt_, sql.c_str(), static_cast<unsigned long>(sql.size())) != 0) {
        std::string err = mysql_stmt_error(stmt_);
        unsigned int code = mysql_stmt_errno(stmt_);
        mysql_stmt_close(stmt_);
        stmt_ = nullptr;
        throw DbException("Prepare failed: " + err + " | SQL: " + sql, code);
    }
}

PreparedStatement::~PreparedStatement() {
    if (stmt_) {
        mysql_stmt_close(stmt_);
        stmt_ = nullptr;
    }
}

PreparedStatement& PreparedStatement::bindString(const std::string& val) {
    Param p;
    p.type = Param::STR;
    p.strVal = val;
    p.length = static_cast<unsigned long>(p.strVal.size());
    p.isNull = 0;
    params_.push_back(std::move(p));
    return *this;
}

PreparedStatement& PreparedStatement::bindInt(long long val) {
    Param p;
    p.type = Param::INT;
    p.intVal = val;
    p.isNull = 0;
    params_.push_back(std::move(p));
    return *this;
}

PreparedStatement& PreparedStatement::bindDouble(double val) {
    Param p;
    p.type = Param::DBL;
    p.dblVal = val;
    p.isNull = 0;
    params_.push_back(std::move(p));
    return *this;
}

PreparedStatement& PreparedStatement::bindDecimal(double val) {
    return bindString(json_helpers::formatDecimal(val));
}

PreparedStatement& PreparedStatement::bindNull() {
    Param p;
    p.type = Param::NIL;
    p.isNull = 1;
    params_.push_back(std::move(p));
    return *this;
}

void PreparedStatement::bindParams() {
    unsigned long expected = mysql_stmt_param_count(stmt_);
    if (expected != params_.size()) {
        throw DbException("Parameter count mismatch: expected " +
                          std::to_string(expected) + ", got " + std::to_string(params_.size()));
    }
    if (params_.empty()) return;

    binds_.assign(params_.size(), MYSQL_BIND{});
    for (size_t i = 0; i < params_.size(); ++i) {
        auto& p = params_[i];
        auto& b = binds_[i];
        std::memset(&b, 0, sizeof(MYSQL_BIND));
        b.is_null = &p.isNull;
        switch (p.type) {
            case Param::STR:
                b.buffer_type = MYSQL_TYPE_STRING;
                b.buffer = const_cast<char*>(p.strVal.data());
                b.buffer_length = static_cast<unsigned long>(p.strVal.size());
                b.length = &p.length;
                break;
            case Param::INT:
                b.buffer_type = MYSQL_TYPE_LONGLONG;
                b.buffer = &p.intVal;
                b.is_unsigned = 0;
                break;
            case Param::DBL:
                b.buffer_type = MYSQL_TYPE_DOUBLE;
                b.buffer = &p.dblVal;
                break;
            case Param::NIL:
                b.buffer_type = MYSQL_TYPE_NULL;
                break;
        }
    }

    if (mysql_stmt_bind_param(stmt_, binds_.data()) != 0) {
        throw DbException(std::string("mysql_stmt_bind_param failed: ") + mysql_stmt_error(stmt_),
                          mysql_stmt_errno(stmt_));
    }
}

unsigned long long PreparedStatement::execute() {
    bindParams();
    if (mysql_stmt_execute(stmt_) != 0) {
        throw DbException(std::string("Execute failed: ") + mysql_stmt_error(stmt_),
                          mysql_stmt_errno(stmt_));
    }
    return mysql_stmt_affected_rows(stmt_);
}

unsigned long long PreparedStatement::lastInsertId() const {
    return mysql_stmt_insert_id(stmt_);
}

std::vector<DbRow> PreparedStatement::query() {
    bindParams();
    if (mysql_stmt_execute(stmt_) != 0) {
        throw DbException(std::string("Query execute failed: ") + mysql_stmt_error(stmt_),
                          mysql_stmt_errno(stmt_));
    }

    MYSQL_RES* meta = mysql_stmt_result_metadata(stmt_);
    if (!meta) {
        return {};
    }

    unsigned int numCols = mysql_num_fields(meta);
    MYSQL_FIELD* fields = mysql_fetch_fields(meta);

    if (mysql_stmt_store_result(stmt_) != 0) {
        std::string err = mysql_stmt_error(stmt_);
        unsigned int code = mysql_stmt_errno(stmt_);
        mysql_free_result(meta);
        throw DbException("mysql_stmt_store_result failed: " + err, code);
    }

    std::vector<MYSQL_BIND> outBinds(numCols);
    std::vector<std::vector<char>> buffers(numCols, std::vector<char>(512, '\0'));
    std::vector<unsigned long> lengths(numCols, 0);
    std::vector<my_bool> nulls(numCols, 0);
    std::vector<my_bool> errors(numCols, 0);

    for (unsigned int i = 0; i < numCols; ++i) {
        std::memset(&outBinds[i], 0, sizeof(MYSQL_BIND));
        outBinds[i].buffer_type = MYSQL_TYPE_STRING;
        outBinds[i].buffer = buffers[i].data();
        outBinds[i].buffer_length = static_cast<unsigned long>(buffers[i].size());
        outBinds[i].length = &lengths[i];
        outBinds[i].is_null = &nulls[i];
        outBinds[i].error = &errors[i];
    }

    if (mysql_stmt_bind_result(stmt_, outBinds.data()) != 0) {
        std::string err = mysql_stmt_error(stmt_);
        unsigned int code = mysql_stmt_errno(stmt_);
        mysql_free_result(meta);
        throw DbException("mysql_stmt_bind_result failed: " + err, code);
    }

    std::vector<DbRow> rows;
    while (true) {
        int rc = mysql_stmt_fetch(stmt_);
        if (rc == MYSQL_NO_DATA) break;
        if (rc == 1) {
            std::string err = mysql_stmt_error(stmt_);
            unsigned int code = mysql_stmt_errno(stmt_);
            mysql_free_result(meta);
            throw DbException("mysql_stmt_fetch failed: " + err, code);
        }

        DbRow row;
        for (unsigned int i = 0; i < numCols; ++i) {
            std::string colName(fields[i].name, fields[i].name_length);
            if (nulls[i]) {
                row.set(colName, DbField{true, ""});
            } else {
                unsigned long actualLen = lengths[i];
                if (errors[i] && actualLen >= buffers[i].size()) {
                    std::vector<char> bigBuf(actualLen + 1, '\0');
                    MYSQL_BIND colBind{};
                    colBind.buffer_type = MYSQL_TYPE_STRING;
                    colBind.buffer = bigBuf.data();
                    colBind.buffer_length = static_cast<unsigned long>(bigBuf.size());
                    colBind.length = &lengths[i];
                    colBind.is_null = &nulls[i];
                    if (mysql_stmt_fetch_column(stmt_, &colBind, i, 0) != 0) {
                        mysql_free_result(meta);
                        throw DbException("mysql_stmt_fetch_column failed");
                    }
                    row.set(colName, DbField{false, std::string(bigBuf.data(), actualLen)});
                } else {
                    row.set(colName, DbField{false, std::string(buffers[i].data(), actualLen)});
                }
            }
        }
        rows.push_back(std::move(row));
    }

    mysql_stmt_free_result(stmt_);
    mysql_free_result(meta);
    return rows;
}

std::optional<DbRow> PreparedStatement::queryOne() {
    auto rows = query();
    if (rows.empty()) return std::nullopt;
    return std::move(rows.front());
}

DbConnection::DbConnection(const std::string& host, unsigned int port,
                           const std::string& user, const std::string& pass,
                           const std::string& dbName)
    : host_(host), port_(port), user_(user), pass_(pass), dbName_(dbName) {
    connect();
}

DbConnection::~DbConnection() {
    if (mysql_) {
        mysql_close(mysql_);
        mysql_ = nullptr;
    }
}

void DbConnection::connect() {
    mysql_ = mysql_init(nullptr);
    if (!mysql_) {
        throw DbException("mysql_init failed");
    }
    mysql_options(mysql_, MYSQL_SET_CHARSET_NAME, "utf8mb4");
    unsigned int timeout = 10;
    mysql_options(mysql_, MYSQL_OPT_CONNECT_TIMEOUT, &timeout);

    if (!mysql_real_connect(mysql_, host_.c_str(), user_.c_str(), pass_.c_str(),
                            dbName_.c_str(), port_, nullptr, 0)) {
        std::string err = mysql_error(mysql_);
        unsigned int code = mysql_errno(mysql_);
        mysql_close(mysql_);
        mysql_ = nullptr;
        throw DbException("MySQL connection failed: " + err, code);
    }
    mysql_set_character_set(mysql_, "utf8mb4");
    inTx_ = false;
}

bool DbConnection::ensureAlive() {
    if (mysql_ && mysql_ping(mysql_) == 0) {
        return true;
    }
    if (mysql_) {
        mysql_close(mysql_);
        mysql_ = nullptr;
    }
    connect();
    return true;
}

PreparedStatement DbConnection::prepare(const std::string& sql) {
    ensureAlive();
    return PreparedStatement(mysql_, sql);
}

void DbConnection::beginTransaction() {
    ensureAlive();
    if (mysql_query(mysql_, "START TRANSACTION") != 0) {
        throw DbException(std::string("START TRANSACTION failed: ") + mysql_error(mysql_),
                          mysql_errno(mysql_));
    }
    inTx_ = true;
}

void DbConnection::commit() {
    if (mysql_query(mysql_, "COMMIT") != 0) {
        throw DbException(std::string("COMMIT failed: ") + mysql_error(mysql_),
                          mysql_errno(mysql_));
    }
    inTx_ = false;
}

void DbConnection::rollback() {
    if (mysql_ && inTx_) {
        mysql_query(mysql_, "ROLLBACK");
        inTx_ = false;
    }
}

DatabasePool::DatabasePool(std::string host, unsigned int port,
                           std::string user, std::string pass,
                           std::string dbName, size_t initialSize, size_t maxSize)
    : host_(std::move(host)), port_(port), user_(std::move(user)),
      pass_(std::move(pass)), dbName_(std::move(dbName)), maxSize_(maxSize) {
    mysql_library_init(0, nullptr, nullptr);
    for (size_t i = 0; i < initialSize; ++i) {
        idle_.push_back(createConnection());
        ++totalCreated_;
    }
}

DatabasePool::~DatabasePool() {
    idle_.clear();
    mysql_library_end();
}

std::unique_ptr<DbConnection> DatabasePool::createConnection() {
    return std::make_unique<DbConnection>(host_, port_, user_, pass_, dbName_);
}

DatabasePool::Guard DatabasePool::acquire() {
    std::unique_lock<std::mutex> lock(mu_);
    while (idle_.empty()) {
        if (totalCreated_ < maxSize_) {
            ++totalCreated_;
            lock.unlock();
            try {
                auto conn = createConnection();
                return Guard(*this, std::move(conn));
            } catch (...) {
                lock.lock();
                --totalCreated_;
                cv_.notify_one();
                throw;
            }
        }
        cv_.wait(lock);
    }
    auto conn = std::move(idle_.back());
    idle_.pop_back();
    lock.unlock();
    conn->ensureAlive();
    return Guard(*this, std::move(conn));
}

void DatabasePool::release(std::unique_ptr<DbConnection> conn) {
    std::lock_guard<std::mutex> lock(mu_);
    idle_.push_back(std::move(conn));
    cv_.notify_one();
}

bool DatabasePool::ping() {
    try {
        auto conn = acquire();
        auto row = conn->prepare("SELECT 1 AS ok").queryOne();
        return row.has_value() && row->integer("ok") == 1;
    } catch (...) {
        return false;
    }
}
