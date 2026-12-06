#include "fileindex.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QThread>

namespace {
bool bindText(sqlite3_stmt *statement, int position, const QByteArray &value) {
    return sqlite3_bind_text64(statement, position, value.constData(), value.size(),
                               SQLITE_TRANSIENT, SQLITE_UTF8) == SQLITE_OK;
}

constexpr int freshnessSeconds = 10 * 60;

QString trigramTerm(const QString &text) {
    if (text.toUcs4().size() < 3 || text.contains(QChar::Null)) return {};
    QString escaped = text;
    escaped.replace('"', "\"\"");
    return '"' + escaped + '"';
}

QString trigramQuery(const QStringList &phrases, const QStringList &keywords) {
    QStringList required;
    for (const QString &phrase : phrases) {
        const QString term = trigramTerm(phrase);
        if (!term.isEmpty()) required.append(term);
    }
    QStringList alternatives;
    for (const QString &keyword : keywords) {
        const QString term = trigramTerm(keyword);
        // The keyword filter is OR: a short term can match on its own.
        if (term.isEmpty()) return required.join(" AND ");
        alternatives.append(term);
    }
    if (!alternatives.isEmpty()) required.append('(' + alternatives.join(" OR ") + ')');
    return required.join(" AND ");
}
}

FileIndex::FileIndex(QStringList directories) {
    directories.removeDuplicates();
    directories.sort();
    scope = QJsonDocument(QJsonArray::fromStringList(directories)).toJson(QJsonDocument::Compact);
}

bool FileIndex::open() {
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (cache.isEmpty()) return false;
    const QString directory = QDir(cache).filePath("file-index");
    if (!QDir().mkpath(directory) ||
        !QFile::setPermissions(directory, QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                             QFileDevice::ExeOwner)) return false;

    sqlite3 *connection = nullptr;
    const QByteArray path = QFile::encodeName(QDir(directory).filePath("index-v3.sqlite3"));
    const int status = sqlite3_open_v2(path.constData(), &connection,
                                     SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    db.reset(connection);
    if (status != SQLITE_OK) return false;
    sqlite3_busy_timeout(db.get(), 250);
    sqlite3_progress_handler(db.get(), 1000, [](void *) -> int {
        return QThread::currentThread()->isInterruptionRequested();
    }, nullptr);

    if (!execute("PRAGMA journal_mode = WAL") ||
        !execute("CREATE TABLE IF NOT EXISTS scopes ("
                 "scope TEXT PRIMARY KEY, refreshed INTEGER NOT NULL) WITHOUT ROWID;"
                 "CREATE TABLE IF NOT EXISTS files ("
                 "id INTEGER PRIMARY KEY, "
                 "scope TEXT NOT NULL, path TEXT NOT NULL, name TEXT NOT NULL, "
                 "extension TEXT NOT NULL, modified INTEGER NOT NULL, size INTEGER NOT NULL, "
                 "is_folder INTEGER NOT NULL, "
                 "UNIQUE(scope, path));"
                 "CREATE INDEX IF NOT EXISTS files_extension ON files(scope, extension);"
                 "CREATE INDEX IF NOT EXISTS files_modified ON files(scope, modified);")) return false;
    hasNameIndex = enableNameIndex();
    return true;
}

bool FileIndex::enableNameIndex() const {
    {
        auto ready = prepare("SELECT 1 FROM sqlite_master WHERE type = 'trigger' AND name = 'index_name_insert'");
        if (ready && sqlite3_step(ready.get()) == SQLITE_ROW) return true;
    }
    if (!execute("BEGIN IMMEDIATE")) return false;
    // The search works with older SQLite builds that don't provide the trigram tokenizer.
    const bool created =
        execute("CREATE VIRTUAL TABLE IF NOT EXISTS file_names USING "
                "fts5(name, content='files', content_rowid='id', tokenize='trigram case_sensitive 1');"
                "CREATE TRIGGER IF NOT EXISTS index_name_insert AFTER INSERT ON files BEGIN "
                "INSERT INTO file_names(rowid, name) VALUES(new.rowid, new.name); END;"
                "CREATE TRIGGER IF NOT EXISTS index_name_delete AFTER DELETE ON files BEGIN "
                "INSERT INTO file_names(file_names, rowid, name) VALUES('delete', old.rowid, old.name); END;"
                "INSERT INTO file_names(file_names) VALUES('rebuild');") && execute("COMMIT");
    if (!created) execute("ROLLBACK");
    return created;
}

bool FileIndex::execute(const char *sql) const {
    return sqlite3_exec(db.get(), sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}

FileIndex::Statement FileIndex::prepare(const QByteArray &sql) const {
    sqlite3_stmt *statement = nullptr;
    sqlite3_prepare_v2(db.get(), sql.constData(), -1, &statement, nullptr);
    return Statement(statement, &sqlite3_finalize);
}

bool FileIndex::isFresh() const {
    auto query = prepare("SELECT refreshed FROM scopes WHERE scope = ?");
    if (!query || !bindText(query.get(), 1, scope) || sqlite3_step(query.get()) != SQLITE_ROW)
        return false;
    const qint64 age = QDateTime::currentSecsSinceEpoch() - sqlite3_column_int64(query.get(), 0);
    return age >= 0 && age < freshnessSeconds;
}

bool FileIndex::beginRefresh() {
    if (!execute("CREATE TEMP TABLE seen (path TEXT PRIMARY KEY) WITHOUT ROWID;"
                 "BEGIN IMMEDIATE")) return false;
    markSeen = prepare("INSERT OR IGNORE INTO seen(path) VALUES (?)");
    updateFile = prepare("INSERT INTO files(scope, path, name, extension, modified, size, is_folder) "
                         "VALUES (?, ?, ?, ?, ?, ?, ?) "
                         "ON CONFLICT(scope, path) DO UPDATE SET "
                         "modified = excluded.modified, size = excluded.size, is_folder = excluded.is_folder "
                         "WHERE files.modified <> excluded.modified OR files.size <> excluded.size "
                         "OR files.is_folder <> excluded.is_folder");
    return markSeen && updateFile && bindText(updateFile.get(), 1, scope);
}

bool FileIndex::addFile(const QFileInfo &file) {
    const QByteArray path = file.absoluteFilePath().toUtf8();
    auto *seen = markSeen.get();
    auto *statement = updateFile.get();
    return sqlite3_reset(seen) == SQLITE_OK && bindText(seen, 1, path) &&
           sqlite3_step(seen) == SQLITE_DONE && sqlite3_reset(statement) == SQLITE_OK &&
           bindText(statement, 2, path) &&
           bindText(statement, 3, file.fileName().toLower().toUtf8()) &&
           bindText(statement, 4, file.suffix().toLower().toUtf8()) &&
           sqlite3_bind_int64(statement, 5, file.lastModified().toMSecsSinceEpoch()) == SQLITE_OK &&
           sqlite3_bind_int64(statement, 6, file.isDir() ? 0 : file.size()) == SQLITE_OK &&
           sqlite3_bind_int(statement, 7, file.isDir()) == SQLITE_OK &&
           sqlite3_step(statement) == SQLITE_DONE;
}

bool FileIndex::finishRefresh() {
    markSeen.reset();
    updateFile.reset();
    auto remove = prepare("DELETE FROM files WHERE scope = ? "
                          "AND NOT EXISTS (SELECT 1 FROM seen WHERE seen.path = files.path)");
    if (!remove || !bindText(remove.get(), 1, scope) || sqlite3_step(remove.get()) != SQLITE_DONE)
        return false;
    auto mark = prepare("INSERT OR REPLACE INTO scopes(scope, refreshed) VALUES (?, ?)");
    return mark && bindText(mark.get(), 1, scope) &&
           sqlite3_bind_int64(mark.get(), 2, QDateTime::currentSecsSinceEpoch()) == SQLITE_OK &&
           sqlite3_step(mark.get()) == SQLITE_DONE && execute("COMMIT");
}

bool FileIndex::findCandidates(const QStringList &extensions, const QDateTime &modifiedSince,
                               qint64 minSize, const QStringList &phrases, const QStringList &keywords,
                               bool includeFiles, bool includeFolders,
                               const std::function<bool(const QString &)> &visit) const {
    const QString indexedQuery = hasNameIndex ? trigramQuery(phrases, keywords) : QString{};
    QByteArray sql = "SELECT path FROM files WHERE ";
    if (!indexedQuery.isEmpty()) {
        // Start from the trigram hits so SQLite doesn't scan every row in the scope.
        sql = "SELECT files.path FROM file_names CROSS JOIN files ON files.id = file_names.rowid "
              "WHERE file_names MATCH ? AND ";
    }
    sql += "scope = ? AND size >= ?";
    if (!includeFiles) sql += " AND is_folder = 1";
    if (!includeFolders) sql += " AND is_folder = 0";
    if (modifiedSince.isValid()) sql += " AND modified >= ?";
    if (!extensions.isEmpty()) {
        sql += " AND extension IN (?";
        for (int i = 1; i < extensions.size(); ++i) sql += ", ?";
        sql += ')';
    }
    // Keep literal checks: FTS is only a candidate filter.
    for (int i = 0; i < phrases.size(); ++i) sql += " AND instr(files.name, ?) > 0";
    if (!keywords.isEmpty()) {
        sql += " AND (instr(files.name, ?) > 0";
        for (int i = 1; i < keywords.size(); ++i) sql += " OR instr(files.name, ?) > 0";
        sql += ')';
    }

    auto query = prepare(sql);
    if (!query) return false;
    int parameter = 1;
    if (!indexedQuery.isEmpty() && !bindText(query.get(), parameter++, indexedQuery.toUtf8()))
        return false;
    if (!bindText(query.get(), parameter++, scope) ||
        sqlite3_bind_int64(query.get(), parameter++, minSize) != SQLITE_OK) return false;
    if (modifiedSince.isValid() &&
        sqlite3_bind_int64(query.get(), parameter++, modifiedSince.toMSecsSinceEpoch()) != SQLITE_OK)
        return false;
    for (const QString &value : extensions + phrases + keywords)
        if (!bindText(query.get(), parameter++, value.toUtf8())) return false;

    int status;
    while ((status = sqlite3_step(query.get())) == SQLITE_ROW) {
        const auto *path = reinterpret_cast<const char *>(sqlite3_column_text(query.get(), 0));
        if (!path) return false;
        if (!visit(QString::fromUtf8(path))) return true;
    }
    return status == SQLITE_DONE;
}
