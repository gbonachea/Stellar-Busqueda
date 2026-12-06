#include "filesearcher.h"
#include "fileindex.h"
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QTextStream>
#include <QStringConverter>
#include <QFile>
#include <QThread>

FileSearcher::FileSearcher(QObject *parent)
    : QObject(parent), maxResults(1000), minFileSize(0),
      searchContent(false), resultCount(0) {
    searchDirs = QStringList(QDir::homePath());
}

void FileSearcher::setSearchDirs(const QStringList &dirs) { searchDirs = dirs; }
void FileSearcher::setExtensions(const QStringList &exts) { extensions = exts; }
void FileSearcher::setKeywords(const QStringList &kws) { keywords = kws; }
void FileSearcher::setExactPhrases(const QStringList &phrases) { exactPhrases = phrases; }
void FileSearcher::setSearchContent(bool sc) { searchContent = sc; }
void FileSearcher::setMaxResults(int max) { maxResults = max; }
void FileSearcher::setMinFileSize(qint64 bytes) { minFileSize = bytes; }
void FileSearcher::setModifiedSince(const QDate &date) { modifiedSince = date; }
void FileSearcher::setRefreshIndex(bool refresh) { refreshIndex = refresh; }
void FileSearcher::setEntryTypes(bool files, bool folders) {
    includeFiles = files;
    includeFolders = folders;
}
void FileSearcher::setExcludedExtensions(const QStringList &exts) { excludedExtensions = exts; }

void FileSearcher::startSearch() {
    fileCount = 0;
    dirCount = 0;
    resultCount = 0;
    emittedPaths.clear();

    // Keep missing volumes out of this snapshot's scope.
    QStringList availableDirectories;
    for (const QString &dir : searchDirs) {
        if (shouldStop()) break;
        const QFileInfo root(dir);
        if (root.isDir() && root.isReadable()) availableDirectories.append(root.absoluteFilePath());
    }
    availableDirectories.removeDuplicates();
    searchDirs = availableDirectories;

    const bool indexed = !shouldStop() && !searchDirs.isEmpty() && searchIndex();
    if (!indexed && !shouldStop()) {
        emit searchPhase("Recorriendo carpetas sin índice…");
        fileCount = 0;
        dirCount = 0;
        for (const QString &dir : searchDirs) {
            if (!visitDirectory(dir, [this](const QFileInfo &file) { return considerFile(file); },
                                false)) break;
        }
    }

    emit searchFinished(resultCount, QThread::currentThread()->isInterruptionRequested(),
                        resultCount >= maxResults, indexed);
}

bool FileSearcher::searchIndex() {
    FileIndex index(searchDirs);
    if (!index.open()) return false;
    if (refreshIndex || !index.isFresh()) {
        emit searchPhase("Actualizando el índice local…");
        if (!index.beginRefresh()) return false;
        for (const QString &dir : searchDirs) {
            if (!visitDirectory(dir, [&index](const QFileInfo &file) { return index.addFile(file); },
                                true)) return false;
        }
        if (shouldStop() || !index.finishRefresh()) return false;
    }

    emit searchPhase("Consultando el índice local…");
    const QDateTime since = modifiedSince.isValid() ? modifiedSince.startOfDay() : QDateTime{};
    const QStringList phrases = searchContent ? QStringList{} : exactPhrases;
    const QStringList nameKeywords = searchContent ? QStringList{} : keywords;
    return index.findCandidates(extensions, since, minFileSize, phrases, nameKeywords,
                                includeFiles, includeFolders,
                                [this](const QString &path) { return considerFile(QFileInfo(path)); });
}

bool FileSearcher::shouldStop() const {
    return resultCount >= maxResults || QThread::currentThread()->isInterruptionRequested();
}

bool FileSearcher::visitDirectory(const QString &dirPath,
                                  const std::function<bool(const QFileInfo &)> &visit,
                                  bool indexing) {
    if (shouldStop()) return false;
    ++dirCount;
    QDirIterator entries(dirPath, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);

    while (!shouldStop() && entries.hasNext()) {
        entries.next();
        const QFileInfo entry = entries.fileInfo();

        if (entry.isDir()) {
            if (entry.isSymLink() || shouldExcludeDir(entry.fileName())) continue;
            if (!visit(entry)) return false;
            if (!visitDirectory(entry.absoluteFilePath(), visit, indexing)) return false;
        } else if (entry.isFile()) {
            if (++fileCount % 100 == 0) emit searchProgress(fileCount, dirCount, indexing);
            if (!visit(entry)) return false;
        }
    }
    return !shouldStop();
}

bool FileSearcher::considerFile(const QFileInfo &file) {
    if (shouldStop()) return false;
    const bool folder = file.isDir();
    if ((folder && (!includeFolders || file.isSymLink())) || (!folder && !includeFiles)) return true;
    const QString suffix = file.suffix().toLower();
    if (!folder && ((!extensions.isEmpty() && !extensions.contains(suffix)) ||
                    excludedExtensions.contains(suffix) ||
                    (searchContent && !supportsContent(suffix)))) return true;
    if ((!folder && (!file.isFile() || file.size() < minFileSize)) ||
        (modifiedSince.isValid() && file.lastModified().date() < modifiedSince)) return true;

    SearchResult result = SearchResult::fromFileInfo(file);
    if (!emittedPaths.contains(result.filePath) && matchesQuery(result) && !shouldStop()) {
        emittedPaths.insert(result.filePath);
        ++resultCount;
        emit resultFound(result);
    }
    return !shouldStop();
}

bool FileSearcher::matchesQuery(SearchResult &result) {
    if (searchContent) return matchesContent(result);
    if (keywords.isEmpty() && exactPhrases.isEmpty()) return true;

    const QString name = result.fileName.toLower();
    const QString baseName = QFileInfo(result.fileName).completeBaseName().toLower();
    for (const QString &phrase : exactPhrases) {
        if (!name.contains(phrase)) return false;
    }

    bool keywordMatch = keywords.isEmpty();
    for (const QString &keyword : keywords) {
        if (name.contains(keyword)) keywordMatch = true;
    }
    if (!keywordMatch) return false;

    const QStringList terms = exactPhrases + keywords;
    const QString fullTerm = terms.join(' ');
    result.relevance = (name == fullTerm || baseName == fullTerm) ? 3 : 2;
    return true;
}

bool FileSearcher::supportsContent(const QString &extension) {
    static const QStringList textExtensions = {"txt", "md", "csv", "log", "xml", "json", "yaml",
                                  "yml", "ini", "cfg", "conf", "html", "htm", "css",
                                  "js", "py", "cpp", "c", "h", "hpp", "java", "rb",
                                  "php", "pl", "sh", "bat", "ps1", "tex", "rtf"};
    return textExtensions.contains(extension);
}

bool FileSearcher::matchesContent(SearchResult &result) {
    QStringList pending = exactPhrases + keywords;
    pending.removeDuplicates();
    if (pending.isEmpty()) return false;

    QFile file(result.filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return false;

    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);

    const int maxLines = 1000;
    for (int i = 0; i < maxLines && !in.atEnd() && !shouldStop(); ++i) {
        const QString line = in.readLine(16384);
        for (qsizetype term = pending.size() - 1; term >= 0; --term) {
            const QString &text = pending.at(term);
            const qsizetype index = line.indexOf(text, 0, Qt::CaseInsensitive);
            if (index < 0) continue;
            if (result.snippet.isEmpty()) {
                const qsizetype start = qMax<qsizetype>(0, index - 45);
                const qsizetype length = qMax<qsizetype>(150, index - start + text.size());
                result.snippet = line.mid(start, length);
                result.snippetMatchStart = index - start;
                result.snippetMatchLength = text.size();
            }
            pending.removeAt(term);
        }
        if (pending.isEmpty()) {
            result.relevance = 1;
            return true;
        }
    }

    return false;
}

bool FileSearcher::shouldExcludeDir(const QString &dirName) {
    static const QStringList excluded = {
        "proc", "sys", "dev", "run", "lost+found",
        "proc", "sys", "etc", "usr", "boot",
        "var/lib", "var/log", "var/cache",
        "snap", "flatpak", "steam", ".steam",
        ".cache", ".local/share/Trash",
        "node_modules", ".git", "__pycache__",
        ".opencode", ".var"
    };
    return excluded.contains(dirName);
}
