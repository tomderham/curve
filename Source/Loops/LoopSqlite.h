/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham

   The modifications for Curve are licensed to you solely under the terms of the
   AGPLv3 license terms.

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/


#pragma once

#include <sqlite3.h>

#include <cstdint>
#include <string>

namespace Loops
{
/** A prepared SQLite statement, finalized when it goes: for the library's index and for reading
    a DAW's databases. A statement that didn't prepare is !ok(), and steps to nothing. */
struct SqlStatement
{
    sqlite3_stmt* s = nullptr;

    SqlStatement (sqlite3* db, const char* sql)  { if (db != nullptr) sqlite3_prepare_v2 (db, sql, -1, &s, nullptr); }
    ~SqlStatement()                              { sqlite3_finalize (s); }

    SqlStatement (const SqlStatement&) = delete;
    SqlStatement& operator= (const SqlStatement&) = delete;

    bool ok() const     { return s != nullptr; }
    bool step()         { return s != nullptr && sqlite3_step (s) == SQLITE_ROW; }
    bool run()          { return s != nullptr && sqlite3_step (s) == SQLITE_DONE; }
    void reset()        { sqlite3_reset (s); sqlite3_clear_bindings (s); }

    std::string text (int column) const
    {
        const auto* t = sqlite3_column_text (s, column);
        return t != nullptr ? std::string ((const char*) t, (size_t) sqlite3_column_bytes (s, column)) : std::string();
    }

    bool isNull (int column) const      { return sqlite3_column_type (s, column) == SQLITE_NULL; }
    double real (int column) const      { return sqlite3_column_double (s, column); }
    int64_t integer (int column) const  { return sqlite3_column_int64 (s, column); }
    const void* blob (int column) const { return sqlite3_column_blob (s, column); }
    int bytes (int column) const        { return sqlite3_column_bytes (s, column); }

    void bind (int index, const std::string& value) { sqlite3_bind_text (s, index, value.c_str(), (int) value.size(), SQLITE_TRANSIENT); }
    void bind (int index, int64_t value)            { sqlite3_bind_int64 (s, index, value); }
    void bind (int index, int value)                { sqlite3_bind_int (s, index, value); }
    void bind (int index, double value)             { sqlite3_bind_double (s, index, value); }
    void bindBlob (int index, const void* data, int size) { sqlite3_bind_blob (s, index, data, size, SQLITE_TRANSIENT); }
    void bindNull (int index)                       { sqlite3_bind_null (s, index); }
};

/** Runs SQL with no results. */
inline bool sqlExec (sqlite3* db, const char* sql)
{
    return db != nullptr && sqlite3_exec (db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}

/** A path as a read-only file: URI, with '%', '?', '#', spaces and non-ASCII escaped. */
inline std::string readOnlyUri (const std::string& path)
{
    static const char* hex = "0123456789ABCDEF";
    std::string uri = "file:";

    for (const char character : path)
    {
        const auto c = static_cast<unsigned char> (character);

        if (c == '%' || c == '?' || c == '#' || c == ' ' || c < 0x20 || c >= 0x7f)
        {
            uri += '%';
            uri += hex[c >> 4];
            uri += hex[c & 15];
        }
        else
        {
            uri += (char) c;
        }
    }

    return uri + "?mode=ro";
}
} // namespace Loops
