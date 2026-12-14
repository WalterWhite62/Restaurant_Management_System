#pragma once
#include <string>
#include <stdexcept>
#include "../ThirdParty/sqlite/sqlite3.h"

// A thin C++ wrapper around SQLite's C API.
//   Statement      one prepared SQL statement; values are bound by position (1, 2, 3...)
//   Database       an open database file, closed automatically
//   DbTransaction  a group of changes that all succeed or are all undone

class DatabaseError : public std::runtime_error {
public:
    explicit DatabaseError(const std::string& message) : std::runtime_error(message) {}
};

class Statement {
private:
    sqlite3* db;
    sqlite3_stmt* stmt;

    void check(int result) {
        if (result != SQLITE_OK) {
            throw DatabaseError(std::string("SQL error: ") + sqlite3_errmsg(db));
        }
    }

public:
    Statement(sqlite3* database, const std::string& sql) : db(database), stmt(nullptr) {
        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
            std::string message = sqlite3_errmsg(db);
            throw DatabaseError("Could not prepare \"" + sql + "\": " + message);
        }
    }

    ~Statement() { sqlite3_finalize(stmt); }

    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    // ---- binding values to the ? placeholders (the first placeholder is 1) ----
    Statement& bindInt(int index, int value) {
        check(sqlite3_bind_int(stmt, index, value));
        return *this;
    }

    Statement& bindDouble(int index, double value) {
        check(sqlite3_bind_double(stmt, index, value));
        return *this;
    }

    Statement& bindText(int index, const std::string& value) {
        check(sqlite3_bind_text(stmt, index, value.c_str(), (int)value.size(), SQLITE_TRANSIENT));
        return *this;
    }

    // ---- running it ----

    // true if a row is ready to read, false when there are no more rows
    bool step() {
        int result = sqlite3_step(stmt);
        if (result == SQLITE_ROW) return true;
        if (result == SQLITE_DONE) return false;
        throw DatabaseError(std::string("SQL error: ") + sqlite3_errmsg(db));
    }

    // run a statement that returns no rows (INSERT, UPDATE, DELETE)
    void run() { step(); }

    // use the statement again with new values
    void reset() {
        sqlite3_reset(stmt);
        sqlite3_clear_bindings(stmt);
    }

    // ---- reading the current row (the first column is 0) ----
    int columnInt(int column) const { return sqlite3_column_int(stmt, column); }

    double columnDouble(int column) const { return sqlite3_column_double(stmt, column); }

    std::string columnText(int column) const {
        const unsigned char* text = sqlite3_column_text(stmt, column);
        return text ? std::string(reinterpret_cast<const char*>(text)) : std::string();
    }
};

class Database {
private:
    sqlite3* db;

public:
    explicit Database(const std::string& path) : db(nullptr) {
        if (sqlite3_open(path.c_str(), &db) != SQLITE_OK) {
            std::string message = db ? sqlite3_errmsg(db) : "out of memory";
            sqlite3_close(db);
            throw DatabaseError("Could not open database \"" + path + "\": " + message);
        }
        try {
            exec("PRAGMA foreign_keys = ON");   // SQLite only enforces foreign keys when asked
        }
        catch (...) {
            sqlite3_close(db);
            throw;
        }
    }

    ~Database() { sqlite3_close(db); }

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    sqlite3* handle() { return db; }

    // run one or more SQL statements that return no data
    void exec(const std::string& sql) {
        char* error = nullptr;
        if (sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &error) != SQLITE_OK) {
            std::string message = error ? error : "unknown error";
            sqlite3_free(error);
            throw DatabaseError("SQL error: " + message);
        }
    }

    // a number stored in the database file, used to tell which version of the tables it has
    int userVersion() {
        Statement s(db, "PRAGMA user_version");
        s.step();
        return s.columnInt(0);
    }

    void setUserVersion(int version) {
        exec("PRAGMA user_version = " + std::to_string(version));
    }
};

// Everything between construction and commit() happens as a unit. If commit() is never
// reached (for example an exception is thrown), the destructor undoes every change.
class DbTransaction {
private:
    Database& db;
    bool finished;

public:
    explicit DbTransaction(Database& database) : db(database), finished(false) {
        db.exec("BEGIN");
    }

    ~DbTransaction() {
        if (!finished) {
            try { db.exec("ROLLBACK"); }
            catch (...) {}
        }
    }

    DbTransaction(const DbTransaction&) = delete;
    DbTransaction& operator=(const DbTransaction&) = delete;

    void commit() {
        db.exec("COMMIT");
        finished = true;
    }
};

// Create the tables if they do not exist yet. Safe to call every time the program starts.
inline void initializeSchema(Database& db) {
    DbTransaction tx(db);

    db.exec(R"sql(
        CREATE TABLE IF NOT EXISTS menu_items (
            id        INTEGER PRIMARY KEY,
            name      TEXT NOT NULL,
            category  TEXT NOT NULL,
            price     REAL NOT NULL CHECK (price > 0)
        );

        CREATE TABLE IF NOT EXISTS users (
            username  TEXT PRIMARY KEY,
            password  TEXT NOT NULL,
            role      TEXT NOT NULL CHECK (role IN ('Admin', 'Waiter', 'Chef', 'Cashier', 'Customer'))
        );

        CREATE TABLE IF NOT EXISTS orders (
            id            INTEGER PRIMARY KEY,
            table_number  INTEGER NOT NULL,
            status        TEXT NOT NULL CHECK (status IN ('Pending', 'Preparing', 'Ready', 'Paid')),
            created_at    TEXT NOT NULL DEFAULT (datetime('now', 'localtime'))
        );

        CREATE TABLE IF NOT EXISTS order_items (
            order_id      INTEGER NOT NULL REFERENCES orders(id) ON DELETE CASCADE,
            menu_item_id  INTEGER NOT NULL,
            name          TEXT NOT NULL,
            price         REAL NOT NULL,
            quantity      INTEGER NOT NULL CHECK (quantity > 0),
            PRIMARY KEY (order_id, menu_item_id)
        );

        CREATE TABLE IF NOT EXISTS payments (
            id            INTEGER PRIMARY KEY,
            order_id      INTEGER NOT NULL REFERENCES orders(id),
            table_number  INTEGER NOT NULL,
            subtotal      REAL NOT NULL,
            tax           REAL NOT NULL,
            total         REAL NOT NULL,
            amount_paid   REAL NOT NULL,
            change_given  REAL NOT NULL,
            paid_at       TEXT NOT NULL DEFAULT (datetime('now', 'localtime'))
        );

        CREATE TABLE IF NOT EXISTS waitlist (
            position    INTEGER PRIMARY KEY,
            name        TEXT NOT NULL,
            party_size  INTEGER NOT NULL CHECK (party_size > 0)
        );

        CREATE TABLE IF NOT EXISTS meta (
            name   TEXT PRIMARY KEY,
            value  TEXT NOT NULL
        );

        CREATE INDEX IF NOT EXISTS idx_orders_status ON orders(status);
        CREATE INDEX IF NOT EXISTS idx_payments_paid_at ON payments(paid_at);
    )sql");

    if (db.userVersion() == 0) db.setUserVersion(1);
    tx.commit();
}