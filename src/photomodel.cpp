#include "photomodel.h"
#include "exifparser.h"

#include <QDate>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QLocale>
#include <QSettings>
#include <QStandardPaths>
#include <algorithm>

namespace {

bool entriesContentEqual(const PhotoEntry &a, const PhotoEntry &b)
{
    return a.filePath == b.filePath
        && a.fileSize == b.fileSize
        && a.lastModified == b.lastModified
        && a.captureDate == b.captureDate
        && a.dateSection == b.dateSection
        && a.revision == b.revision
        && a.isFavorite == b.isFavorite
        && a.isTrashed == b.isTrashed;
}

bool isSubsequenceByPath(const QVector<PhotoEntry> &smaller, const QVector<PhotoEntry> &larger)
{
    if (smaller.size() >= larger.size())
        return false;
    int si = 0;
    for (int li = 0; li < larger.size() && si < smaller.size(); ++li) {
        if (smaller[si].filePath == larger[li].filePath)
            ++si;
    }
    return si == smaller.size();
}

} // namespace

PhotoModel::PhotoModel(QObject *parent)
    : QAbstractListModel(parent)
{
    loadMetadata();

    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(250);
    connect(&m_refreshTimer, &QTimer::timeout, this, &PhotoModel::refresh);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this]() {
        m_refreshTimer.start();
    });

    refresh();
}

int PhotoModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return m_filteredEntries.size();
}

QVariant PhotoModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_filteredEntries.size())
        return {};

    const PhotoEntry &entry = m_filteredEntries.at(index.row());
    switch (role) {
    case FilePathRole:     return entry.filePath;
    case FileUrlRole:      return entry.fileUrl;
    case FileNameRole:     return entry.fileName;
    case FolderRole:       return entry.folder;
    case DateSectionRole:  return entry.dateSection;
    case LastModifiedRole: return entry.lastModified.toString(QStringLiteral("yyyy-MM-dd hh:mm"));
    case FileSizeRole:     return formatFileSize(entry.fileSize);
    case RevisionRole:     return entry.revision;
    case IsFavoriteRole:   return entry.isFavorite;
    case IsTrashedRole:    return entry.isTrashed;
    default:               return {};
    }
}

QHash<int, QByteArray> PhotoModel::roleNames() const
{
    return {
        {FilePathRole,     "filePath"},
        {FileUrlRole,      "fileUrl"},
        {FileNameRole,     "fileName"},
        {FolderRole,       "folder"},
        {DateSectionRole,  "dateSection"},
        {LastModifiedRole, "lastModified"},
        {FileSizeRole,     "fileSize"},
        {RevisionRole,     "revision"},
        {IsFavoriteRole,   "isFavorite"},
        {IsTrashedRole,    "isTrashed"}
    };
}

void PhotoModel::setFolderFilter(const QString &filter)
{
    if (m_folderFilter == filter)
        return;
    m_folderFilter = filter;
    rebuildFilteredList(true);
    emit folderFilterChanged();
}

void PhotoModel::setSearchQuery(const QString &query)
{
    const QString trimmed = query.trimmed();
    if (m_searchQuery == trimmed)
        return;
    m_searchQuery = trimmed;
    rebuildFilteredList(true);
    emit searchQueryChanged();
}

void PhotoModel::setSortBy(const QString &field)
{
    const QString normalized = field.toLower();
    if (m_sortBy == normalized)
        return;
    m_sortBy = normalized;
    rebuildFilteredList(true);
    emit sortChanged();
}

void PhotoModel::setSortDescending(bool desc)
{
    if (m_sortDescending == desc)
        return;
    m_sortDescending = desc;
    rebuildFilteredList(true);
    emit sortChanged();
}

QStringList PhotoModel::albumNames() const
{
    QStringList names = m_albums.keys();
    names.sort(Qt::CaseInsensitive);
    return names;
}

QString PhotoModel::sanitizeAlbumName(const QString &name)
{
    QString out;
    out.reserve(name.size());
    for (const QChar ch : name) {
        if (ch.isPrint())
            out.append(ch);
        else if (ch.isSpace())
            out.append(QLatin1Char(' '));
    }
    out = out.simplified();
    if (out.size() > 64)
        out.truncate(64);
    return out.trimmed();
}

QString PhotoModel::trashDirPath() const
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty())
        base = QDir::homePath() + QStringLiteral("/.local/share/cutie-photos");
    return QDir(base).filePath(QStringLiteral("trash"));
}

void PhotoModel::loadMetadata()
{
    QSettings settings(QStringLiteral("Cutie"), QStringLiteral("cutie-photos"));

    const QStringList favList = settings.value(QStringLiteral("favorites")).toStringList();
    m_favorites = QSet<QString>(favList.begin(), favList.end());

    m_albums.clear();
    const int albumCount = settings.beginReadArray(QStringLiteral("albumEntries"));
    for (int i = 0; i < albumCount; ++i) {
        settings.setArrayIndex(i);
        const QString name = sanitizeAlbumName(settings.value(QStringLiteral("name")).toString());
        if (!name.isEmpty()) {
            const QStringList paths = settings.value(QStringLiteral("paths")).toStringList();
            m_albums.insert(name, QSet<QString>(paths.begin(), paths.end()));
        }
    }
    settings.endArray();

    // Migrate legacy group format if array was empty.
    if (m_albums.isEmpty()) {
        settings.beginGroup(QStringLiteral("albums"));
        for (const QString &album : settings.childKeys()) {
            const QString clean = sanitizeAlbumName(album);
            if (!clean.isEmpty()) {
                const QStringList paths = settings.value(album).toStringList();
                m_albums.insert(clean, QSet<QString>(paths.begin(), paths.end()));
            }
        }
        settings.endGroup();
    }

    m_trashOriginalPaths.clear();
    const int trashCount = settings.beginReadArray(QStringLiteral("trashEntries"));
    for (int i = 0; i < trashCount; ++i) {
        settings.setArrayIndex(i);
        const QString trashPath = settings.value(QStringLiteral("trashPath")).toString();
        const QString origPath = settings.value(QStringLiteral("origPath")).toString();
        if (!trashPath.isEmpty() && !origPath.isEmpty())
            m_trashOriginalPaths.insert(trashPath, origPath);
    }
    settings.endArray();
}

void PhotoModel::saveMetadata() const
{
    QSettings settings(QStringLiteral("Cutie"), QStringLiteral("cutie-photos"));
    settings.setValue(QStringLiteral("favorites"), QStringList(m_favorites.begin(), m_favorites.end()));

    // Clean up legacy group keys and write safe indexed arrays (immune to '/' in paths or album names).
    settings.remove(QStringLiteral("albums"));
    settings.remove(QStringLiteral("albumEntries"));
    settings.beginWriteArray(QStringLiteral("albumEntries"), m_albums.size());
    int aIdx = 0;
    for (auto it = m_albums.constBegin(); it != m_albums.constEnd(); ++it) {
        settings.setArrayIndex(aIdx++);
        settings.setValue(QStringLiteral("name"), it.key());
        settings.setValue(QStringLiteral("paths"), QStringList(it.value().begin(), it.value().end()));
    }
    settings.endArray();

    settings.remove(QStringLiteral("trashMap"));
    settings.remove(QStringLiteral("trashEntries"));
    settings.beginWriteArray(QStringLiteral("trashEntries"), m_trashOriginalPaths.size());
    int tIdx = 0;
    for (auto it = m_trashOriginalPaths.constBegin(); it != m_trashOriginalPaths.constEnd(); ++it) {
        settings.setArrayIndex(tIdx++);
        settings.setValue(QStringLiteral("trashPath"), it.key());
        settings.setValue(QStringLiteral("origPath"), it.value());
    }
    settings.endArray();
}

void PhotoModel::refresh()
{
    const int oldTotal = m_allEntries.size();
    const int oldPics = m_picturesCount;
    const int oldDls = m_downloadsCount;
    const int oldFavs = m_favoritesCount;
    const int oldTrash = m_trashEntries.size();

    QVector<PhotoEntry> scanned;
    QSet<QString> seenCanonical;
    QStringList watchedDirs;

    const QString picturesDir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    const QString downloadsDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);

    if (!picturesDir.isEmpty() && QDir(picturesDir).exists())
        scanDirectory(picturesDir, QStringLiteral("Pictures"), false, scanned, seenCanonical, watchedDirs);

    if (!downloadsDir.isEmpty() && QDir(downloadsDir).exists() && downloadsDir != picturesDir)
        scanDirectory(downloadsDir, QStringLiteral("Downloads"), false, scanned, seenCanonical, watchedDirs);

    m_picturesCount = 0;
    m_downloadsCount = 0;
    m_favoritesCount = 0;
    for (PhotoEntry &entry : scanned) {
        entry.isFavorite = m_favorites.contains(entry.filePath);
        if (entry.folder == QLatin1String("Pictures"))
            ++m_picturesCount;
        else if (entry.folder == QLatin1String("Downloads"))
            ++m_downloadsCount;
        if (entry.isFavorite)
            ++m_favoritesCount;
    }

    QVector<PhotoEntry> trashed;
    QSet<QString> seenTrash;
    const QString trashDir = trashDirPath();
    if (QDir(trashDir).exists())
        scanDirectory(trashDir, QStringLiteral("Trash"), true, trashed, seenTrash, watchedDirs);

    const QStringList existingWatched = m_watcher.directories();
    if (!existingWatched.isEmpty())
        m_watcher.removePaths(existingWatched);
    watchedDirs.removeDuplicates();
    if (!watchedDirs.isEmpty())
        m_watcher.addPaths(watchedDirs);

    m_allEntries = std::move(scanned);
    m_trashEntries = std::move(trashed);

    rebuildFilteredList(false);

    if (m_allEntries.size() != oldTotal
        || m_picturesCount != oldPics
        || m_downloadsCount != oldDls
        || m_favoritesCount != oldFavs
        || m_trashEntries.size() != oldTrash) {
        emit statsChanged();
    }
}

QDateTime PhotoModel::resolveCaptureDate(const QString &filePath, const QString &ext,
                                         const QDateTime &lastModified)
{
    if (ext != QLatin1String("jpg") && ext != QLatin1String("jpeg"))
        return lastModified;

    const qint64 mtimeMs = lastModified.toMSecsSinceEpoch();
    auto cached = m_exifDateCache.constFind(filePath);
    if (cached != m_exifDateCache.constEnd() && cached->first == mtimeMs)
        return cached->second.isValid() ? cached->second : lastModified;

    const QVariantMap exif = ExifParser::readExif(filePath);
    const QDateTime dt = ExifParser::parseExifDateTime(exif.value(QStringLiteral("dateTaken")).toString());
    m_exifDateCache.insert(filePath, qMakePair(mtimeMs, dt));
    return dt.isValid() ? dt : lastModified;
}

void PhotoModel::scanDirectory(const QString &rootPath, const QString &folderLabel, bool isTrash,
                               QVector<PhotoEntry> &outEntries, QSet<QString> &seenCanonical,
                               QStringList &watchedDirs)
{
    static const QSet<QString> allowedExts = {
        QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"),
        QStringLiteral("webp"), QStringLiteral("bmp"), QStringLiteral("gif"),
        QStringLiteral("heic"), QStringLiteral("avif")
    };

    watchedDirs.append(rootPath);

    // Watch all non-hidden subdirectories so changes inside nested folders trigger refreshes.
    QDirIterator dirIt(rootPath, QDir::Dirs | QDir::Readable | QDir::NoDotAndDotDot,
                       QDirIterator::Subdirectories);
    while (dirIt.hasNext()) {
        dirIt.next();
        const QString subPath = dirIt.filePath();
        const QString relDir = QDir(rootPath).relativeFilePath(subPath);
        const QStringList dirParts = relDir.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        bool hiddenDir = false;
        for (const QString &part : dirParts) {
            if (part.startsWith(QLatin1Char('.'))) {
                hiddenDir = true;
                break;
            }
        }
        if (!hiddenDir)
            watchedDirs.append(dirIt.fileInfo().absoluteFilePath());
    }

    QDirIterator it(rootPath, QDir::Files | QDir::Readable | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);

    while (it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        const QString filePath = fi.absoluteFilePath();

        // Skip hidden files or files inside hidden subdirectories.
        const QString relPath = QDir(rootPath).relativeFilePath(filePath);
        const QStringList parts = relPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        bool isHidden = false;
        for (const QString &part : parts) {
            if (part.startsWith(QLatin1Char('.'))) {
                isHidden = true;
                break;
            }
        }
        if (isHidden)
            continue;

        const QString ext = fi.suffix().toLower();
        if (!allowedExts.contains(ext))
            continue;

        const QString canonical = fi.canonicalFilePath();
        const QString key = canonical.isEmpty() ? filePath : canonical;
        if (seenCanonical.contains(key))
            continue;
        seenCanonical.insert(key);

        PhotoEntry entry;
        entry.filePath = filePath;
        entry.fileUrl = QUrl::fromLocalFile(filePath);
        entry.fileName = fi.fileName();
        entry.folder = folderLabel;
        entry.lastModified = fi.lastModified();
        entry.captureDate = resolveCaptureDate(filePath, ext, entry.lastModified);
        entry.dateSection = computeDateSection(entry.captureDate);
        entry.fileSize = fi.size();
        entry.revision = m_revisions.value(filePath, 0);
        entry.isTrashed = isTrash;
        outEntries.append(entry);
    }
}

void PhotoModel::rebuildFilteredList(bool forceReset)
{
    QVector<PhotoEntry> next;

    const bool viewingTrash = (m_folderFilter == QLatin1String("trash"));
    const QVector<PhotoEntry> &source = viewingTrash ? m_trashEntries : m_allEntries;
    const bool viewingAlbum = m_folderFilter.startsWith(QLatin1String("album:"));
    const QString albumName = viewingAlbum ? m_folderFilter.mid(6) : QString();
    const QSet<QString> albumSet = viewingAlbum ? m_albums.value(albumName) : QSet<QString>();

    next.reserve(source.size());
    for (const PhotoEntry &entry : source) {
        if (!viewingTrash) {
            if (m_folderFilter == QLatin1String("pictures") && entry.folder != QLatin1String("Pictures"))
                continue;
            if (m_folderFilter == QLatin1String("downloads") && entry.folder != QLatin1String("Downloads"))
                continue;
            if (m_folderFilter == QLatin1String("favorites") && !entry.isFavorite)
                continue;
            if (viewingAlbum && !albumSet.contains(entry.filePath))
                continue;
        }

        if (!m_searchQuery.isEmpty()
            && !entry.fileName.contains(m_searchQuery, Qt::CaseInsensitive)
            && !entry.folder.contains(m_searchQuery, Qt::CaseInsensitive)) {
            continue;
        }

        next.append(entry);
    }

    // Sort according to user preference.
    std::sort(next.begin(), next.end(),
              [this](const PhotoEntry &a, const PhotoEntry &b) {
                  int cmp = 0;
                  if (m_sortBy == QLatin1String("name")) {
                      cmp = a.fileName.compare(b.fileName, Qt::CaseInsensitive);
                  } else if (m_sortBy == QLatin1String("size")) {
                      cmp = (a.fileSize < b.fileSize) ? -1 : (a.fileSize > b.fileSize ? 1 : 0);
                  } else {
                      cmp = (a.captureDate < b.captureDate) ? -1 : (a.captureDate > b.captureDate ? 1 : 0);
                  }
                  if (cmp == 0)
                      cmp = a.fileName.compare(b.fileName, Qt::CaseInsensitive);
                  return m_sortDescending ? (cmp > 0) : (cmp < 0);
              });

    applyFilteredEntries(std::move(next), forceReset);
}

void PhotoModel::applyFilteredEntries(QVector<PhotoEntry> &&next, bool forceReset)
{
    const int oldCount = m_filteredEntries.size();

    if (!forceReset) {
        // Fast path 1: identical ordered paths & date sections -> emit dataChanged only for modified rows.
        if (next.size() == oldCount) {
            bool sameOrder = true;
            for (int i = 0; i < oldCount; ++i) {
                if (next[i].filePath != m_filteredEntries[i].filePath
                    || next[i].dateSection != m_filteredEntries[i].dateSection) {
                    sameOrder = false;
                    break;
                }
            }
            if (sameOrder) {
                for (int i = 0; i < oldCount; ++i) {
                    if (!entriesContentEqual(m_filteredEntries[i], next[i])) {
                        m_filteredEntries[i] = next[i];
                        const QModelIndex idx = index(i, 0);
                        emit dataChanged(idx, idx);
                    }
                }
                return;
            }
        }

        // Fast path 2: pure removal of 1 or more rows (e.g. trashing, deleting, or unfavoriting in Favorites).
        if (isSubsequenceByPath(next, m_filteredEntries)) {
            QVector<int> keepOldIndices;
            keepOldIndices.reserve(next.size());
            int ni = 0;
            for (int oi = 0; oi < m_filteredEntries.size() && ni < next.size(); ++oi) {
                if (m_filteredEntries[oi].filePath == next[ni].filePath) {
                    keepOldIndices.append(oi);
                    ++ni;
                }
            }

            QVector<bool> keepMask(m_filteredEntries.size(), false);
            for (int idx : keepOldIndices)
                keepMask[idx] = true;

            int i = m_filteredEntries.size() - 1;
            while (i >= 0) {
                if (keepMask[i]) {
                    --i;
                    continue;
                }
                const int last = i;
                while (i >= 0 && !keepMask[i])
                    --i;
                const int first = i + 1;
                beginRemoveRows(QModelIndex(), first, last);
                m_filteredEntries.remove(first, last - first + 1);
                endRemoveRows();
            }

            for (int r = 0; r < m_filteredEntries.size(); ++r) {
                if (!entriesContentEqual(m_filteredEntries[r], next[r])) {
                    m_filteredEntries[r] = next[r];
                    const QModelIndex idx = index(r, 0);
                    emit dataChanged(idx, idx);
                }
            }
            emit countChanged();
            return;
        }

        // Fast path 3: pure insertion of 1 or more rows (e.g. saveCopy or new photo added).
        if (isSubsequenceByPath(m_filteredEntries, next)) {
            int oi = 0;
            for (int ni = 0; ni < next.size(); ) {
                if (oi < m_filteredEntries.size() && m_filteredEntries[oi].filePath == next[ni].filePath) {
                    if (!entriesContentEqual(m_filteredEntries[oi], next[ni])) {
                        m_filteredEntries[oi] = next[ni];
                        const QModelIndex idx = index(oi, 0);
                        emit dataChanged(idx, idx);
                    }
                    ++oi;
                    ++ni;
                } else {
                    const int first = oi;
                    int insEnd = ni;
                    while (insEnd < next.size()
                           && (oi >= m_filteredEntries.size()
                               || next[insEnd].filePath != m_filteredEntries[oi].filePath)) {
                        ++insEnd;
                    }
                    const int count = insEnd - ni;
                    beginInsertRows(QModelIndex(), first, first + count - 1);
                    for (int k = 0; k < count; ++k)
                        m_filteredEntries.insert(first + k, next[ni + k]);
                    endInsertRows();
                    oi += count;
                    ni = insEnd;
                }
            }
            emit countChanged();
            return;
        }
    }

    beginResetModel();
    m_filteredEntries = std::move(next);
    endResetModel();
    if (m_filteredEntries.size() != oldCount)
        emit countChanged();
}

QVariantMap PhotoModel::get(int index) const
{
    QVariantMap map;
    if (index < 0 || index >= m_filteredEntries.size())
        return map;

    const PhotoEntry &entry = m_filteredEntries.at(index);
    map.insert(QStringLiteral("filePath"), entry.filePath);
    map.insert(QStringLiteral("fileUrl"), entry.fileUrl);
    map.insert(QStringLiteral("fileName"), entry.fileName);
    map.insert(QStringLiteral("folder"), entry.folder);
    map.insert(QStringLiteral("dateSection"), entry.dateSection);
    map.insert(QStringLiteral("lastModified"), entry.lastModified.toString(QStringLiteral("yyyy-MM-dd hh:mm")));
    map.insert(QStringLiteral("fileSize"), formatFileSize(entry.fileSize));
    map.insert(QStringLiteral("revision"), entry.revision);
    map.insert(QStringLiteral("isFavorite"), entry.isFavorite);
    map.insert(QStringLiteral("isTrashed"), entry.isTrashed);
    return map;
}

int PhotoModel::indexOfPath(const QString &filePath) const
{
    for (int i = 0; i < m_filteredEntries.size(); ++i) {
        if (m_filteredEntries.at(i).filePath == filePath)
            return i;
    }
    return -1;
}

void PhotoModel::notifyFileModified(const QString &filePath)
{
    m_revisions[filePath] = m_revisions.value(filePath, 0) + 1;
    m_exifDateCache.remove(filePath);
    refresh();
}

bool PhotoModel::toggleFavorite(int index)
{
    if (index < 0 || index >= m_filteredEntries.size())
        return false;

    const QString path = m_filteredEntries.at(index).filePath;
    const bool nowFav = !m_favorites.contains(path);
    if (nowFav)
        m_favorites.insert(path);
    else
        m_favorites.remove(path);

    saveMetadata();
    refresh();
    return nowFav;
}

void PhotoModel::setBatchFavorite(const QVariantList &indices, bool favorite)
{
    for (const QVariant &v : indices) {
        const int idx = v.toInt();
        if (idx < 0 || idx >= m_filteredEntries.size())
            continue;
        const QString path = m_filteredEntries.at(idx).filePath;
        if (favorite)
            m_favorites.insert(path);
        else
            m_favorites.remove(path);
    }
    saveMetadata();
    refresh();
}

bool PhotoModel::createAlbum(const QString &name)
{
    const QString clean = sanitizeAlbumName(name);
    if (clean.isEmpty() || m_albums.contains(clean))
        return false;

    m_albums.insert(clean, {});
    saveMetadata();
    emit albumsChanged();
    return true;
}

bool PhotoModel::deleteAlbum(const QString &name)
{
    const QString clean = sanitizeAlbumName(name);
    const QString key = m_albums.contains(name) ? name : clean;
    if (!m_albums.remove(key))
        return false;

    if (m_folderFilter == QLatin1String("album:") + key)
        setFolderFilter(QStringLiteral("all"));

    saveMetadata();
    emit albumsChanged();
    return true;
}

void PhotoModel::addBatchToAlbum(const QVariantList &indices, const QString &albumName)
{
    const QString clean = sanitizeAlbumName(albumName);
    if (clean.isEmpty())
        return;

    QSet<QString> &set = m_albums[clean];
    for (const QVariant &v : indices) {
        const int idx = v.toInt();
        if (idx >= 0 && idx < m_filteredEntries.size())
            set.insert(m_filteredEntries.at(idx).filePath);
    }
    saveMetadata();
    emit albumsChanged();
    if (m_folderFilter == QLatin1String("album:") + clean)
        rebuildFilteredList(false);
}

void PhotoModel::removeBatchFromAlbum(const QVariantList &indices, const QString &albumName)
{
    if (!m_albums.contains(albumName))
        return;

    QSet<QString> &set = m_albums[albumName];
    for (const QVariant &v : indices) {
        const int idx = v.toInt();
        if (idx >= 0 && idx < m_filteredEntries.size())
            set.remove(m_filteredEntries.at(idx).filePath);
    }
    saveMetadata();
    if (m_folderFilter == QLatin1String("album:") + albumName)
        rebuildFilteredList(false);
}

bool PhotoModel::moveToTrash(int index)
{
    return moveBatchToTrash({index}) > 0;
}

int PhotoModel::moveBatchToTrash(const QVariantList &indices)
{
    QStringList paths;
    for (const QVariant &v : indices) {
        const int idx = v.toInt();
        if (idx >= 0 && idx < m_filteredEntries.size() && !m_filteredEntries.at(idx).isTrashed)
            paths.append(m_filteredEntries.at(idx).filePath);
    }
    if (paths.isEmpty())
        return 0;

    const QString trashDir = trashDirPath();
    QDir().mkpath(trashDir);

    int moved = 0;
    for (const QString &srcPath : paths) {
        const QFileInfo fi(srcPath);
        const QString suffix = fi.suffix();
        QString destPath = QDir(trashDir).filePath(fi.fileName());
        int n = 2;
        while (QFileInfo::exists(destPath)) {
            const QString candidate = suffix.isEmpty()
                ? QStringLiteral("%1_%2").arg(fi.completeBaseName()).arg(n)
                : QStringLiteral("%1_%2.%3").arg(fi.completeBaseName()).arg(n).arg(suffix);
            destPath = QDir(trashDir).filePath(candidate);
            ++n;
        }

        if (QFile::rename(srcPath, destPath)) {
            m_trashOriginalPaths.insert(destPath, srcPath);
            ++moved;
        }
    }

    if (moved > 0) {
        saveMetadata();
        refresh();
    }
    return moved;
}

bool PhotoModel::restoreFromTrash(int index)
{
    return restoreBatchFromTrash({index}) > 0;
}

int PhotoModel::restoreBatchFromTrash(const QVariantList &indices)
{
    QStringList trashPaths;
    for (const QVariant &v : indices) {
        const int idx = v.toInt();
        if (idx >= 0 && idx < m_filteredEntries.size() && m_filteredEntries.at(idx).isTrashed)
            trashPaths.append(m_filteredEntries.at(idx).filePath);
    }
    if (trashPaths.isEmpty())
        return 0;

    const QString fallbackDir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    int restored = 0;

    for (const QString &tPath : trashPaths) {
        const QFileInfo fi(tPath);
        QString destPath = m_trashOriginalPaths.value(tPath);
        if (destPath.isEmpty())
            destPath = QDir(fallbackDir).filePath(fi.fileName());

        QDir().mkpath(QFileInfo(destPath).absolutePath());
        if (QFileInfo::exists(destPath)) {
            const QFileInfo dfi(destPath);
            const QString suffix = dfi.suffix();
            int n = 2;
            do {
                const QString candidate = suffix.isEmpty()
                    ? QStringLiteral("%1_restored_%2").arg(dfi.completeBaseName()).arg(n)
                    : QStringLiteral("%1_restored_%2.%3").arg(dfi.completeBaseName()).arg(n).arg(suffix);
                destPath = QDir(dfi.absolutePath()).filePath(candidate);
                ++n;
            } while (QFileInfo::exists(destPath));
        }

        if (QFile::rename(tPath, destPath)) {
            m_trashOriginalPaths.remove(tPath);
            ++restored;
        }
    }

    if (restored > 0) {
        saveMetadata();
        refresh();
    }
    return restored;
}

bool PhotoModel::deletePhoto(int index)
{
    return deleteBatchPermanently({index}) > 0;
}

int PhotoModel::deleteBatchPermanently(const QVariantList &indices)
{
    QStringList paths;
    for (const QVariant &v : indices) {
        const int idx = v.toInt();
        if (idx >= 0 && idx < m_filteredEntries.size())
            paths.append(m_filteredEntries.at(idx).filePath);
    }
    if (paths.isEmpty())
        return 0;

    int deleted = 0;
    for (const QString &path : paths) {
        const QString origPath = m_trashOriginalPaths.value(path);
        if (QFile::remove(path)) {
            m_revisions.remove(path);
            m_exifDateCache.remove(path);
            m_favorites.remove(path);
            m_trashOriginalPaths.remove(path);
            if (!origPath.isEmpty()) {
                m_revisions.remove(origPath);
                m_exifDateCache.remove(origPath);
                m_favorites.remove(origPath);
            }
            for (auto it = m_albums.begin(); it != m_albums.end(); ++it) {
                it.value().remove(path);
                if (!origPath.isEmpty())
                    it.value().remove(origPath);
            }
            ++deleted;
        }
    }

    if (deleted > 0) {
        saveMetadata();
        refresh();
    }
    return deleted;
}

void PhotoModel::emptyTrash()
{
    // Only empty entries matching current filter when a search query is active in Trash view,
    // or all trash entries when no search filter is active.
    const QVector<PhotoEntry> targets = (!m_searchQuery.isEmpty() && m_folderFilter == QLatin1String("trash"))
        ? m_filteredEntries
        : m_trashEntries;

    for (const PhotoEntry &entry : targets) {
        if (!entry.isTrashed)
            continue;
        const QString path = entry.filePath;
        const QString origPath = m_trashOriginalPaths.value(path);
        if (QFile::remove(path)) {
            m_revisions.remove(path);
            m_exifDateCache.remove(path);
            m_favorites.remove(path);
            m_trashOriginalPaths.remove(path);
            if (!origPath.isEmpty()) {
                m_revisions.remove(origPath);
                m_exifDateCache.remove(origPath);
                m_favorites.remove(origPath);
            }
            for (auto it = m_albums.begin(); it != m_albums.end(); ++it) {
                it.value().remove(path);
                if (!origPath.isEmpty())
                    it.value().remove(origPath);
            }
        }
    }
    saveMetadata();
    refresh();
}

QString PhotoModel::imageResolution(const QString &filePath) const
{
    QImageReader reader(filePath);
    reader.setAutoTransform(true);
    const QSize sz = reader.size();
    if (!sz.isValid())
        return tr("Unknown");
    return QStringLiteral("%1 × %2").arg(sz.width()).arg(sz.height());
}

QVariantMap PhotoModel::photoDetails(const QString &filePath) const
{
    QVariantMap details = ExifParser::readExif(filePath);
    details.insert(QStringLiteral("resolution"), imageResolution(filePath));
    return details;
}

QVariantMap PhotoModel::photoHistogram(const QString &filePath) const
{
    return ExifParser::computeHistogram(filePath);
}

QString PhotoModel::formatFileSize(qint64 bytes)
{
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 KB").arg(QString::number(bytes / 1024.0, 'f', 1));
    return QStringLiteral("%1 MB").arg(QString::number(bytes / (1024.0 * 1024.0), 'f', 2));
}

QString PhotoModel::computeDateSection(const QDateTime &dt)
{
    const QDate date = dt.date();
    const QDate today = QDate::currentDate();
    if (date == today)
        return tr("Today");
    if (date == today.addDays(-1))
        return tr("Yesterday");
    if (date >= today.addDays(-7) && date <= today)
        return tr("This Week");
    return QLocale().toString(date, QStringLiteral("MMMM yyyy"));
}
