#ifndef PHOTOMODEL_H
#define PHOTOMODEL_H

#include <QAbstractListModel>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QHash>
#include <QPair>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

struct PhotoEntry {
    QString filePath;
    QUrl fileUrl;
    QString fileName;
    QString folder;
    QString dateSection;
    QDateTime lastModified;
    QDateTime captureDate;
    qint64 fileSize = 0;
    int revision = 0;
    bool isFavorite = false;
    bool isTrashed = false;
};

class PhotoModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY statsChanged)
    Q_PROPERTY(int picturesCount READ picturesCount NOTIFY statsChanged)
    Q_PROPERTY(int downloadsCount READ downloadsCount NOTIFY statsChanged)
    Q_PROPERTY(int favoritesCount READ favoritesCount NOTIFY statsChanged)
    Q_PROPERTY(int trashCount READ trashCount NOTIFY statsChanged)

    // Filter: "all", "pictures", "downloads", "favorites", "trash", or "album:<name>"
    Q_PROPERTY(QString folderFilter READ folderFilter WRITE setFolderFilter NOTIFY folderFilterChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY searchQueryChanged)
    Q_PROPERTY(QString sortBy READ sortBy WRITE setSortBy NOTIFY sortChanged)
    Q_PROPERTY(bool sortDescending READ sortDescending WRITE setSortDescending NOTIFY sortChanged)
    Q_PROPERTY(QStringList albumNames READ albumNames NOTIFY albumsChanged)

public:
    enum Roles {
        FilePathRole = Qt::UserRole + 1,
        FileUrlRole,
        FileNameRole,
        FolderRole,
        DateSectionRole,
        LastModifiedRole,
        FileSizeRole,
        RevisionRole,
        IsFavoriteRole,
        IsTrashedRole
    };

    explicit PhotoModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int totalCount() const { return m_allEntries.size(); }
    int picturesCount() const { return m_picturesCount; }
    int downloadsCount() const { return m_downloadsCount; }
    int favoritesCount() const { return m_favoritesCount; }
    int trashCount() const { return m_trashEntries.size(); }

    QString folderFilter() const { return m_folderFilter; }
    void setFolderFilter(const QString &filter);

    QString searchQuery() const { return m_searchQuery; }
    void setSearchQuery(const QString &query);

    QString sortBy() const { return m_sortBy; }
    void setSortBy(const QString &field);

    bool sortDescending() const { return m_sortDescending; }
    void setSortDescending(bool desc);

    QStringList albumNames() const;

    // Basic model helpers
    Q_INVOKABLE void refresh();
    Q_INVOKABLE QVariantMap get(int index) const;
    Q_INVOKABLE int indexOfPath(const QString &filePath) const;
    Q_INVOKABLE void notifyFileModified(const QString &filePath);

    // Favorites
    Q_INVOKABLE bool toggleFavorite(int index);
    Q_INVOKABLE void setBatchFavorite(const QVariantList &indices, bool favorite);

    // Custom albums
    Q_INVOKABLE bool createAlbum(const QString &name);
    Q_INVOKABLE bool deleteAlbum(const QString &name);
    Q_INVOKABLE void addBatchToAlbum(const QVariantList &indices, const QString &albumName);
    Q_INVOKABLE void removeBatchFromAlbum(const QVariantList &indices, const QString &albumName);

    // Trash / Recently Deleted
    Q_INVOKABLE bool moveToTrash(int index);
    Q_INVOKABLE int moveBatchToTrash(const QVariantList &indices);
    Q_INVOKABLE bool restoreFromTrash(int index);
    Q_INVOKABLE int restoreBatchFromTrash(const QVariantList &indices);
    Q_INVOKABLE bool deletePhoto(int index);
    Q_INVOKABLE int deleteBatchPermanently(const QVariantList &indices);
    Q_INVOKABLE void emptyTrash();

    // Metadata, EXIF & RGB histogram
    Q_INVOKABLE QString imageResolution(const QString &filePath) const;
    Q_INVOKABLE QVariantMap photoDetails(const QString &filePath) const;
    Q_INVOKABLE QVariantMap photoHistogram(const QString &filePath) const;

signals:
    void countChanged();
    void statsChanged();
    void folderFilterChanged();
    void searchQueryChanged();
    void sortChanged();
    void albumsChanged();

private:
    void loadMetadata();
    void saveMetadata() const;
    QString trashDirPath() const;
    static QString sanitizeAlbumName(const QString &name);

    void rebuildFilteredList(bool forceReset = false);
    void applyFilteredEntries(QVector<PhotoEntry> &&next, bool forceReset);
    void scanDirectory(const QString &rootPath, const QString &folderLabel, bool isTrash,
                       QVector<PhotoEntry> &outEntries, QSet<QString> &seenCanonical,
                       QStringList &watchedDirs);
    QDateTime resolveCaptureDate(const QString &filePath, const QString &ext,
                                 const QDateTime &lastModified);
    static QString formatFileSize(qint64 bytes);
    static QString computeDateSection(const QDateTime &dt);

    QVector<PhotoEntry> m_allEntries;
    QVector<PhotoEntry> m_trashEntries;
    QVector<PhotoEntry> m_filteredEntries;
    QHash<QString, int> m_revisions;
    QHash<QString, QPair<qint64, QDateTime>> m_exifDateCache;

    // Persisted user metadata
    QSet<QString> m_favorites;
    QHash<QString, QSet<QString>> m_albums;        // albumName -> set of filePaths
    QHash<QString, QString> m_trashOriginalPaths;  // trashFilePath -> originalFilePath

    QString m_folderFilter = QStringLiteral("all");
    QString m_searchQuery;
    QString m_sortBy = QStringLiteral("date");
    bool m_sortDescending = true;

    int m_picturesCount = 0;
    int m_downloadsCount = 0;
    int m_favoritesCount = 0;

    QFileSystemWatcher m_watcher;
    QTimer m_refreshTimer;
};

#endif // PHOTOMODEL_H
