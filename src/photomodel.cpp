#include "photomodel.h"
#include "exifparser.h"

#include <QDate>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QSettings>
#include <QStandardPaths>
#include <algorithm>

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
    rebuildFilteredList();
    emit folderFilterChanged();
}

void PhotoModel::setSearchQuery(const QString &query)
{
    const QString trimmed = query.trimmed();
    if (m_searchQuery == trimmed)
        return;
    m_searchQuery = trimmed;
    rebuildFilteredList();
    emit searchQueryChanged();
}

void PhotoModel::setSortBy(const QString &field)
{
    const QString normalized = field.toLower();
    if (m_sortBy == normalized)
        return;
    m_sortBy = normalized;
    rebuildFilteredList();
    emit sortChanged();
}

void PhotoModel::setSortDescending(bool desc)
{
    if (m_sortDescending == desc)
        return;
    m_sortDescending = desc;
    rebuildFilteredList();
    emit sortChanged();
}

QStringList PhotoModel::albumNames() const
{
    QStringList names = m_albums.keys();
    names.sort(Qt::CaseInsensitive);
    return names;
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
    settings.beginGroup(QStringLiteral("albums"));
    for (const QString &album : settings.childKeys()) {
        const QStringList paths = settings.value(album).toStringList();
        m_albums.insert(album, QSet<QString>(paths.begin(), paths.end()));
    }
    settings.endGroup();

    m_trashOriginalPaths.clear();
    settings.beginGroup(QStringLiteral("trashMap"));
    for (const QString &key : settings.childKeys())
        m_trashOriginalPaths.insert(key, settings.value(key).toString());
    settings.endGroup();
}

void PhotoModel::saveMetadata() const
{
    QSettings settings(QStringLiteral("Cutie"), QStringLiteral("cutie-photos"));
    settings.setValue(QStringLiteral("favorites"), QStringList(m_favorites.begin(), m_favorites.end()));

    settings.remove(QStringLiteral("albums"));
    settings.beginGroup(QStringLiteral("albums"));
    for (auto it = m_albums.constBegin(); it != m_albums.constEnd(); ++it)
        settings.setValue(it.key(), QStringList(it.value().begin(), it.value().end()));
    settings.endGroup();

    settings.remove(QStringLiteral("trashMap"));
    settings.beginGroup(QStringLiteral("trashMap"));
    for (auto it = m_trashOriginalPaths.constBegin(); it != m_trashOriginalPaths.constEnd(); ++it)
        settings.setValue(it.key(), it.value());
    settings.endGroup();
}

void PhotoModel::refresh()
{
    QVector<PhotoEntry> scanned;
    QSet<QString> seenCanonical;

    const QString picturesDir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    const QString downloadsDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);

    const QStringList existingWatched = m_watcher.directories();
    if (!existingWatched.isEmpty())
        m_watcher.removePaths(existingWatched);

    if (!picturesDir.isEmpty() && QDir(picturesDir).exists()) {
        m_watcher.addPath(picturesDir);
        scanDirectory(picturesDir, QStringLiteral("Pictures"), false, scanned, seenCanonical);
    }
    if (!downloadsDir.isEmpty() && QDir(downloadsDir).exists() && downloadsDir != picturesDir) {
        m_watcher.addPath(downloadsDir);
        scanDirectory(downloadsDir, QStringLiteral("Downloads"), false, scanned, seenCanonical);
    }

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
        scanDirectory(trashDir, QStringLiteral("Trash"), true, trashed, seenTrash);

    m_allEntries = std::move(scanned);
    m_trashEntries = std::move(trashed);
    rebuildFilteredList();
}

void PhotoModel::scanDirectory(const QString &rootPath, const QString &folderLabel, bool isTrash,
                               QVector<PhotoEntry> &outEntries, QSet<QString> &seenCanonical)
{
    static const QSet<QString> allowedExts = {
        QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"),
        QStringLiteral("webp"), QStringLiteral("bmp"), QStringLiteral("gif"),
        QStringLiteral("heic"), QStringLiteral("avif")
    };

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

        if (!allowedExts.contains(fi.suffix().toLower()))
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
        entry.dateSection = computeDateSection(entry.lastModified);
        entry.fileSize = fi.size();
        entry.revision = m_revisions.value(filePath, 0);
        entry.isTrashed = isTrash;
        outEntries.append(entry);
    }
}

void PhotoModel::rebuildFilteredList()
{
    beginResetModel();
    m_filteredEntries.clear();

    const bool viewingTrash = (m_folderFilter == QLatin1String("trash"));
    const QVector<PhotoEntry> &source = viewingTrash ? m_trashEntries : m_allEntries;
    const bool viewingAlbum = m_folderFilter.startsWith(QLatin1String("album:"));
    const QString albumName = viewingAlbum ? m_folderFilter.mid(6) : QString();
    const QSet<QString> albumSet = viewingAlbum ? m_albums.value(albumName) : QSet<QString>();

    m_filteredEntries.reserve(source.size());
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

        m_filteredEntries.append(entry);
    }

    // Sort according to user preference.
    std::sort(m_filteredEntries.begin(), m_filteredEntries.end(),
              [this](const PhotoEntry &a, const PhotoEntry &b) {
                  int cmp = 0;
                  if (m_sortBy == QLatin1String("name")) {
                      cmp = a.fileName.compare(b.fileName, Qt::CaseInsensitive);
                  } else if (m_sortBy == QLatin1String("size")) {
                      cmp = (a.fileSize < b.fileSize) ? -1 : (a.fileSize > b.fileSize ? 1 : 0);
                  } else {
                      cmp = (a.lastModified < b.lastModified) ? -1 : (a.lastModified > b.lastModified ? 1 : 0);
                  }
                  if (cmp == 0)
                      cmp = a.fileName.compare(b.fileName, Qt::CaseInsensitive);
                  return m_sortDescending ? (cmp > 0) : (cmp < 0);
              });

    endResetModel();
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
    const QString clean = name.trimmed();
    if (clean.isEmpty() || m_albums.contains(clean))
        return false;

    m_albums.insert(clean, {});
    saveMetadata();
    emit albumsChanged();
    return true;
}

bool PhotoModel::deleteAlbum(const QString &name)
{
    if (!m_albums.remove(name))
        return false;

    if (m_folderFilter == QLatin1String("album:") + name)
        setFolderFilter(QStringLiteral("all"));

    saveMetadata();
    emit albumsChanged();
    return true;
}

void PhotoModel::addBatchToAlbum(const QVariantList &indices, const QString &albumName)
{
    const QString clean = albumName.trimmed();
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
        rebuildFilteredList();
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
        rebuildFilteredList();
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
        QString destPath = QDir(trashDir).filePath(fi.fileName());
        int n = 2;
        while (QFileInfo::exists(destPath)) {
            destPath = QDir(trashDir).filePath(
                QStringLiteral("%1_%2.%3").arg(fi.completeBaseName()).arg(n).arg(fi.suffix()));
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
            int n = 2;
            do {
                destPath = QDir(dfi.absolutePath()).filePath(
                    QStringLiteral("%1_restored_%2.%3").arg(dfi.completeBaseName()).arg(n).arg(dfi.suffix()));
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
        if (QFile::remove(path)) {
            m_revisions.remove(path);
            m_favorites.remove(path);
            m_trashOriginalPaths.remove(path);
            for (auto it = m_albums.begin(); it != m_albums.end(); ++it)
                it.value().remove(path);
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
    for (const PhotoEntry &entry : m_trashEntries) {
        QFile::remove(entry.filePath);
        m_trashOriginalPaths.remove(entry.filePath);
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
        return QStringLiteral("Unknown");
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
        return QStringLiteral("Today");
    if (date == today.addDays(-1))
        return QStringLiteral("Yesterday");
    if (date >= today.addDays(-7))
        return QStringLiteral("This Week");
    return date.toString(QStringLiteral("MMMM yyyy"));
}
