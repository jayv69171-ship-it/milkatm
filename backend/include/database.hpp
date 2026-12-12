#pragma once
#include <mysql/mysql.h>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

struct DbException : public std::runtime_error {
    unsigned int mysqlErrno;
    DbException(const std::string& msg, unsigned int err = 0)
        : std::runtime_error(msg), mysqlErrno(err) {}
};

struct DbField {
    bool isNull = true;
    std::string value;

    std::string asString(const std::string& def = "") const {
        return isNull ? def : value;
    }
    long long asInt(long long def = 0) const {
        if (isNull || value.empty()) return def;
        return std::stoll(value);
    }
    double asDouble(double def = 0.0) const {
        if (isNull || value.empty()) return def;
        return std::stod(value);
    }
    bool asBool(bool def = false) const {
        if (isNull || value.empty()) return def;
        return value != "0" && value != "false";
    }
};

class DbRow {
public:
    void set(const std::string& col, DbField field) {
        fields_[col] = std::move(field);
    }
    bool has(const std::string& col) const {
        return fields_.find(col) != fields_.end();
    }
    const DbField& get(const std::string& col) const {
        static const DbField kEmpty{};
        auto it = fields_.find(col);
        return it == fields_.end() ? kEmpty : it->second;
    }
    std::string str(const std::string& col, const std::string& def = "") const {
        return get(col).asString(def);
    }
    long long integer(const std::string& col, long long def = 0) const {
        return get(col).asInt(def);
    }
    double dbl(const std::string& col, double def = 0.0) const {
        return get(col).asDouble(def);
    }
    bool boolean(const std::string& col, bool def = false) const {
        return get(col).asBool(def);
    }
    bool isNull(const std::string& col) const {
        return get(col).isNull;
    }

private:
    std::unordered_map<std::string, DbField> fields_;
};

class DbConnection;

class PreparedStatement {
public:
    PreparedStatement(MYSQL* mysql, const std::string& sql);
    ~PreparedStatement();

    PreparedStatement(const PreparedStatement&) = delete;
    PreparedStatement& operator=(const PreparedStatement&) = delete;

    PreparedStatement& bindString(const std::string& val);
    PreparedStatement& bindInt(long long val);
    PreparedStatement& bindDouble(double val);
    PreparedStatement& bindDecimal(double val);
    PreparedStatement& bindNull();

    unsigned long long execute();
    unsigned long long lastInsertId() const;
    std::vector<DbRow> query();
    std::optional<DbRow> queryOne();

private:
    struct Param {
        enum Type { STR, INT, DBL, NIL } type = NIL;
        std::string strVal;
        long long intVal = 0;
        double dblVal = 0.0;
        unsigned long length = 0;
        my_bool isNull = 0;
    };

    void bindParams();

    MYSQL* mysql_;
    MYSQL_STMT* stmt_ = nullptr;
    std::vector<Param> params_;
    std::vector<MYSQL_BIND> binds_;
};

class DbConnection {
public:
    DbConnection(const std::string& host, unsigned int port,
                 const std::string& user, const std::string& pass,
                 const std::string& dbName);
    ~DbConnection();

    DbConnection(const DbConnection&) = delete;
    DbConnection& operator=(const DbConnection&) = delete;

    bool ensureAlive();
    PreparedStatement prepare(const std::string& sql);

    void beginTransaction();
    void commit();
    void rollback();
    bool inTransaction() const { return inTx_; }

    MYSQL* raw() { return mysql_; }

private:
    void connect();

    std::string host_;
    unsigned int port_;
    std::string user_;
    std::string pass_;
    std::string dbName_;
    MYSQL* mysql_ = nullptr;
    bool inTx_ = false;
};

class TransactionGuard {
public:
    explicit TransactionGuard(DbConnection& conn) : conn_(conn) {
        conn_.beginTransaction();
    }
    ~TransactionGuard() {
        if (!committed_) {
            try { conn_.rollback(); } catch (...) {}
        }
    }
    void commit() {
        conn_.commit();
        committed_ = true;
    }
    TransactionGuard(const TransactionGuard&) = delete;
    TransactionGuard& operator=(const TransactionGuard&) = delete;

private:
    DbConnection& conn_;
    bool committed_ = false;
};

class DatabasePool {
public:
    DatabasePool(std::string host, unsigned int port,
                 std::string user, std::string pass,
                 std::string dbName, size_t initialSize = 4, size_t maxSize = 16);
    ~DatabasePool();

    class Guard {
    public:
        Guard(DatabasePool& pool, std::unique_ptr<DbConnection> conn)
            : pool_(pool), conn_(std::move(conn)) {}
        ~Guard() {
            if (conn_) {
                if (conn_->inTransaction()) {
                    try { conn_->rollback(); } catch (...) {}
                }
                pool_.release(std::move(conn_));
            }
        }
        DbConnection& operator*() { return *conn_; }
        DbConnection* operator->() { return conn_.get(); }
        Guard(const Guard&) = delete;
        Guard& operator=(const Guard&) = delete;

    private:
        DatabasePool& pool_;
        std::unique_ptr<DbConnection> conn_;
    };

    Guard acquire();
    bool ping();

private:
    void release(std::unique_ptr<DbConnection> conn);
    std::unique_ptr<DbConnection> createConnection();

    std::string host_;
    unsigned int port_;
    std::string user_;
    std::string pass_;
    std::string dbName_;
    size_t maxSize_;
    size_t totalCreated_ = 0;

    std::mutex mu_;
    std::condition_variable cv_;
    std::vector<std::unique_ptr<DbConnection>> idle_;
};
