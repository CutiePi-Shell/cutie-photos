#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QImageWriter>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#ifdef Q_OS_UNIX
#include <utime.h>
#endif

#include "exifparser.h"
#include "imagepipeline.h"
#include "photoeditor.h"
#include "photomodel.h"

namespace {

// Builds a minimal valid JPEG containing an EXIF APP1 block for testing metadata parsing & preservation.
QByteArray makeJpegWithExif(const QImage &img, const QString &make, const QString &model,
                            quint16 iso, const QString &dateOriginal, quint16 orientation = 1)
{
    QByteArray jpeg;
    QBuffer buf(&jpeg);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "JPG", 92);
    buf.close();

    QByteArray tiff;
    auto appendU16 = [&](quint16 v) {
        tiff.append(char(v & 0xFF));
        tiff.append(char((v >> 8) & 0xFF));
    };
    auto appendU32 = [&](quint32 v) {
        tiff.append(char(v & 0xFF));
        tiff.append(char((v >> 8) & 0xFF));
        tiff.append(char((v >> 16) & 0xFF));
        tiff.append(char((v >> 24) & 0xFF));
    };

    tiff.append("II", 2);
    appendU16(0x002A);
    appendU32(8); // IFD0 offset

    const quint16 numEntries = 5;
    appendU16(numEntries);
    const quint32 dataOff = 8 + 2 + numEntries * 12 + 4;

    QByteArray extra;
    auto addAsciiEntry = [&](quint16 tag, const QString &s) {
        const QByteArray b = s.toLatin1() + '\0';
        appendU16(tag);
        appendU16(2); // ASCII
        appendU32(quint32(b.size()));
        if (b.size() <= 4) {
            tiff.append(b.leftJustified(4, '\0'));
        } else {
            appendU32(dataOff + quint32(extra.size()));
            extra.append(b);
        }
    };

    addAsciiEntry(0x010F, make);
    addAsciiEntry(0x0110, model);

    // Orientation (0x0112)
    appendU16(0x0112);
    appendU16(3); // SHORT
    appendU32(1);
    appendU16(orientation);
    appendU16(0);

    // ISOSpeedRatings (0x8827)
    appendU16(0x8827);
    appendU16(3); // SHORT
    appendU32(1);
    appendU16(iso);
    appendU16(0);

    addAsciiEntry(0x9003, dateOriginal);
    appendU32(0); // next IFD = 0
    tiff.append(extra);

    const QByteArray app1Payload = QByteArray("Exif\0\0", 6) + tiff;
    const quint16 segLen = quint16(app1Payload.size() + 2);
    QByteArray app1;
    app1.append(char(0xFF));
    app1.append(char(0xE1));
    app1.append(char((segLen >> 8) & 0xFF));
    app1.append(char(segLen & 0xFF));
    app1.append(app1Payload);

    jpeg.insert(2, app1);
    return jpeg;
}

} // namespace

class TstCutiePhotos : public QObject
{
    Q_OBJECT

public:
    explicit TstCutiePhotos(const QString &picturesDir, const QString &downloadsDir)
        : m_picturesDir(picturesDir)
        , m_downloadsDir(downloadsDir)
    {
    }

private slots:
    void init()
    {
        // Start each test with clean Pictures, Downloads, Trash, and QSettings state.
        QDir(m_picturesDir).removeRecursively();
        QDir(m_downloadsDir).removeRecursively();
        const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (!appData.isEmpty())
            QDir(appData).removeRecursively();

        QDir().mkpath(m_picturesDir);
        QDir().mkpath(m_downloadsDir);

        QSettings settings(QStringLiteral("Cutie"), QStringLiteral("cutie-photos"));
        settings.clear();
        settings.sync();
    }

    void testMetadataPersistenceAcrossRestart()
    {
        QImage img(48, 48, QImage::Format_RGB32);
        img.fill(QColor(30, 110, 210));
        const QString picPath = m_picturesDir + QStringLiteral("/pic1.jpg");
        const QString dlPath = m_downloadsDir + QStringLiteral("/from_downloads.jpg");
        QVERIFY(img.save(picPath, "JPG"));
        QVERIFY(img.save(dlPath, "JPG"));

        {
            PhotoModel m1;
            QCOMPARE(m1.totalCount(), 2);
            QVERIFY(m1.createAlbum(QStringLiteral("2026/Summer Trip")));
            QVERIFY(m1.createAlbum(QStringLiteral("Family")));
            const int picIdx = m1.indexOfPath(picPath);
            QVERIFY(picIdx >= 0);
            m1.addBatchToAlbum({picIdx}, QStringLiteral("2026/Summer Trip"));

            const int dlIdx = m1.indexOfPath(dlPath);
            QVERIFY(dlIdx >= 0);
            QVERIFY(m1.moveToTrash(dlIdx));
            QCOMPARE(m1.trashCount(), 1);
        }

        // Simulate app restart: new PhotoModel instance reloads QSettings metadata.
        PhotoModel m2;
        QVERIFY(m2.albumNames().contains(QStringLiteral("2026/Summer Trip")));
        QVERIFY(m2.albumNames().contains(QStringLiteral("Family")));

        m2.setFolderFilter(QStringLiteral("album:2026/Summer Trip"));
        QCOMPARE(m2.rowCount(), 1);
        QCOMPARE(m2.get(0).value(QStringLiteral("filePath")).toString(), picPath);

        m2.setFolderFilter(QStringLiteral("trash"));
        QCOMPARE(m2.rowCount(), 1);
        QVERIFY(m2.restoreFromTrash(0));

        // Restored file must return to its original Downloads path, not fallback Pictures.
        QVERIFY(QFileInfo::exists(dlPath));
        QVERIFY(!QFileInfo::exists(m_picturesDir + QStringLiteral("/from_downloads.jpg")));
    }

    void testIncrementalModelUpdates()
    {
        QImage img(32, 32, QImage::Format_RGB32);
        img.fill(Qt::darkCyan);
        QVERIFY(img.save(m_picturesDir + QStringLiteral("/a.jpg"), "JPG"));
        QVERIFY(img.save(m_picturesDir + QStringLiteral("/b.jpg"), "JPG"));
        QVERIFY(img.save(m_picturesDir + QStringLiteral("/c.jpg"), "JPG"));

        PhotoModel m;
        QCOMPARE(m.rowCount(), 3);

        QSignalSpy spyReset(&m, &PhotoModel::modelReset);
        QSignalSpy spyCount(&m, &PhotoModel::countChanged);
        QSignalSpy spyStats(&m, &PhotoModel::statsChanged);
        QSignalSpy spyData(&m, &PhotoModel::dataChanged);
        QSignalSpy spyRemoved(&m, &PhotoModel::rowsRemoved);

        // Toggling favorite in "all" view must emit dataChanged + statsChanged without resetting model.
        QVERIFY(m.toggleFavorite(1));
        QCOMPARE(spyReset.count(), 0);
        QCOMPARE(spyCount.count(), 0);
        QCOMPARE(spyData.count(), 1);
        QCOMPARE(spyStats.count(), 1);
        QCOMPARE(m.favoritesCount(), 1);

        // Moving one item to Trash must remove the row incrementally without resetting model.
        spyData.clear();
        spyStats.clear();
        QVERIFY(m.moveToTrash(1));
        QCOMPARE(spyReset.count(), 0);
        QCOMPARE(spyRemoved.count(), 1);
        QCOMPARE(spyCount.count(), 1);
        QCOMPARE(m.rowCount(), 2);
    }

    void testWritableFormatsAndOverwriteOptions()
    {
        // Minimal valid 1x1 GIF89a (Qt reads GIF by default, but cannot encode GIF).
        const QByteArray minGif = QByteArray::fromHex(
            "47494638396101000100800000ffffff00000021f90401000000002c00000000010001000002024401003b");
        const QString gifPath = m_picturesDir + QStringLiteral("/clip.gif");
        {
            QFile f(gifPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(minGif);
        }

        PhotoEditor ed;
        QVERIFY(ed.loadImage(gifPath));
        QVERIFY(!ed.canOverwrite());
        ed.setBrightness(0.2);
        QVERIFY(!ed.saveOverwrite());
        // Save as Copy must fall back cleanly to a writable format (JPG).
        const QString copyFromGif = ed.saveCopy();
        QVERIFY(!copyFromGif.isEmpty());
        QVERIFY(QFileInfo::exists(copyFromGif));

        // Overwriting a writable JPEG with "50%" resize must apply the resize atomically.
        QImage src(200, 120, QImage::Format_RGB32);
        src.fill(QColor(180, 90, 40));
        const QString jpgPath = m_picturesDir + QStringLiteral("/resizable.jpg");
        QVERIFY(src.save(jpgPath, "JPG", 92));

        QVERIFY(ed.loadImage(jpgPath));
        QVERIFY(ed.canOverwrite());
        ed.setContrast(0.15);
        QVERIFY(ed.saveOverwriteWithOptions(QStringLiteral("50%"), 85));

        QImage reloaded(jpgPath);
        QCOMPARE(reloaded.width(), 100);
        QCOMPARE(reloaded.height(), 60);
    }

    void testExifPreservationAndDateGrouping()
    {
        QImage sample(80, 60, QImage::Format_RGB32);
        sample.fill(QColor(60, 120, 180));
        const QString exifPath = m_picturesDir + QStringLiteral("/camera_shot.jpg");
        {
            QFile f(exifPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            // Include non-upright EXIF Orientation=6 to verify saved EXIF resets Orientation to 1.
            f.write(makeJpegWithExif(sample, QStringLiteral("Canon"),
                                     QStringLiteral("Canon EOS R5"), 400,
                                     QStringLiteral("2023:06:15 10:30:00"), 6));
        }

#ifdef Q_OS_UNIX
        const QDateTime oldDt(QDate(2023, 6, 15), QTime(10, 30, 0));
        struct utimbuf ut;
        ut.actime = oldDt.toSecsSinceEpoch();
        ut.modtime = oldDt.toSecsSinceEpoch();
        utime(exifPath.toUtf8().constData(), &ut);
#endif

        PhotoModel m;
        const int idxBefore = m.indexOfPath(exifPath);
        QVERIFY(idxBefore >= 0);
        const QString sectionBefore = m.get(idxBefore).value(QStringLiteral("dateSection")).toString();
        QVERIFY(sectionBefore != QStringLiteral("Today"));

        PhotoEditor ed;
        QVERIFY(ed.loadImage(exifPath));
        ed.setBrightness(0.15);
        QVERIFY(ed.saveOverwriteWithOptions(QStringLiteral("original"), 90));
        m.notifyFileModified(exifPath);

        const QVariantMap afterExif = ExifParser::readExif(exifPath);
        QCOMPARE(afterExif.value(QStringLiteral("camera")).toString(), QStringLiteral("Canon EOS R5"));
        QCOMPARE(afterExif.value(QStringLiteral("iso")).toString(), QStringLiteral("ISO 400"));
        QCOMPARE(afterExif.value(QStringLiteral("dateTaken")).toString(), QStringLiteral("2023:06:15 10:30:00"));

        const int idxAfter = m.indexOfPath(exifPath);
        QVERIFY(idxAfter >= 0);
        QCOMPARE(m.get(idxAfter).value(QStringLiteral("dateSection")).toString(), sectionBefore);
    }

    void testEmptyTrashSearchScopeAndMetadataCleanup()
    {
        QImage img(32, 32, QImage::Format_RGB32);
        img.fill(Qt::magenta);
        const QString p1 = m_picturesDir + QStringLiteral("/alpha.jpg");
        const QString p2 = m_picturesDir + QStringLiteral("/beta.jpg");
        QVERIFY(img.save(p1, "JPG"));
        QVERIFY(img.save(p2, "JPG"));

        PhotoModel m;
        int idx1 = m.indexOfPath(p1);
        QVERIFY(idx1 >= 0);
        m.toggleFavorite(idx1);
        QVERIFY(m.createAlbum(QStringLiteral("KeepClean")));
        idx1 = m.indexOfPath(p1);
        m.addBatchToAlbum({idx1}, QStringLiteral("KeepClean"));

        // Move both to trash.
        QVERIFY(m.moveToTrash(m.indexOfPath(p1)));
        QVERIFY(m.moveToTrash(m.indexOfPath(p2)));
        QCOMPARE(m.trashCount(), 2);

        // In Trash view with a search filter matching only "alpha", emptyTrash deletes only "alpha".
        m.setFolderFilter(QStringLiteral("trash"));
        m.setSearchQuery(QStringLiteral("alpha"));
        QCOMPARE(m.rowCount(), 1);
        m.emptyTrash();
        QCOMPARE(m.trashCount(), 1);

        // Stale original path for deleted "alpha" must be purged from persisted favorites and albums.
        QSettings s(QStringLiteral("Cutie"), QStringLiteral("cutie-photos"));
        QVERIFY(!s.value(QStringLiteral("favorites")).toStringList().contains(p1));

        const int albumCount = s.beginReadArray(QStringLiteral("albumEntries"));
        for (int i = 0; i < albumCount; ++i) {
            s.setArrayIndex(i);
            if (s.value(QStringLiteral("name")).toString() == QLatin1String("KeepClean"))
                QVERIFY(!s.value(QStringLiteral("paths")).toStringList().contains(p1));
        }
        s.endArray();
    }

    void testRecursiveSubdirectoryWatcher()
    {
        const QString subDir = m_picturesDir + QStringLiteral("/Vacation2026");
        QDir().mkpath(subDir);
        QImage img(24, 24, QImage::Format_RGB32);
        img.fill(Qt::yellow);
        QVERIFY(img.save(subDir + QStringLiteral("/one.jpg"), "JPG"));

        PhotoModel m;
        QCOMPARE(m.totalCount(), 1);

        // Drop a second photo into the nested subfolder without calling m.refresh().
        QVERIFY(img.save(subDir + QStringLiteral("/two.jpg"), "JPG"));
        QTRY_COMPARE_WITH_TIMEOUT(m.totalCount(), 2, 2000);
    }

    void testMarkupStabilityAcrossCropAndRotation()
    {
        QImage base(200, 200, QImage::Format_ARGB32);
        base.fill(Qt::white);
        for (int y = 145; y < 155; ++y)
            for (int x = 145; x < 155; ++x)
                base.setPixelColor(x, y, Qt::black);

        const QString path = m_picturesDir + QStringLiteral("/markup_target.png");
        QVERIFY(base.save(path, "PNG"));

        PhotoEditor ed;
        QVERIFY(ed.loadImage(path));
        ed.setCropRect(0.5, 0.5, 0.5, 0.5);

        // Draw red stroke at center (0.5, 0.5) of cropped quadrant -> over (150, 150) of full image.
        ed.beginStroke(QStringLiteral("pen"), QColor(255, 0, 0), 0.06, 0.5, 0.5);
        ed.endStroke();

        const QImage cropped = ed.previewImageSnapshot();
        QCOMPARE(cropped.size(), QSize(100, 100));
        QCOMPARE(cropped.pixelColor(50, 50), QColor(255, 0, 0));

        // Switch to Transform tab (uncropped preview): stroke must remain anchored at (150, 150).
        ed.setCropMode(true);
        const QImage uncropped = ed.previewImageSnapshot();
        QCOMPARE(uncropped.size(), QSize(200, 200));
        QCOMPARE(uncropped.pixelColor(150, 150), QColor(255, 0, 0));
        QCOMPARE(uncropped.pixelColor(100, 100), QColor(255, 255, 255));

        // Rotate 90 deg CW: (150, 150) maps to (200 - 150, 150) = (50, 150).
        ed.rotateRight();
        const QImage rotatedUncropped = ed.previewImageSnapshot();
        QCOMPARE(rotatedUncropped.pixelColor(50, 150), QColor(255, 0, 0));
    }

    void testAsyncRenderAndUndoRedo()
    {
        QImage img(160, 120, QImage::Format_RGB32);
        img.fill(QColor(100, 100, 100));
        const QString path = m_picturesDir + QStringLiteral("/async_edit.jpg");
        QVERIFY(img.save(path, "JPG"));

        PhotoEditor ed;
        QVERIFY(ed.loadImage(path));
        const int revInitial = ed.revision();

        ed.beginBatchEdit();
        for (int i = 1; i <= 10; ++i)
            ed.setBrightness(i * 0.05);
        QTRY_VERIFY_WITH_TIMEOUT(ed.revision() > revInitial, 2000);
        ed.endBatchEdit();

        QVERIFY(ed.canUndo());
        QVERIFY(qFuzzyCompare(ed.brightness(), 0.5));
        ed.undo();
        QVERIFY(EditState::nearZero(ed.brightness()));
        QVERIFY(ed.canRedo());
        ed.redo();
        QVERIFY(qFuzzyCompare(ed.brightness(), 0.5));
    }

    void testMalformedExifOverflowSafety()
    {
        // Case 1: ExposureTime rational offset 0x7FFFFFFC (previously triggered 32-bit signed overflow + SIGSEGV).
        auto makeCraftedExif = [](quint16 tag, quint16 type, quint32 count, quint32 valOff, quint32 ifd0 = 8) {
            QByteArray evil;
            evil.append(char(0xFF)); evil.append(char(0xD8));
            evil.append(char(0xFF)); evil.append(char(0xE1));
            QByteArray tiff;
            tiff.append("II", 2);
            tiff.append(char(0x2A)); tiff.append(char(0x00));
            tiff.append(char(ifd0 & 0xFF));
            tiff.append(char((ifd0 >> 8) & 0xFF));
            tiff.append(char((ifd0 >> 16) & 0xFF));
            tiff.append(char((ifd0 >> 24) & 0xFF));
            tiff.append(char(0x01)); tiff.append(char(0x00));
            tiff.append(char(tag & 0xFF)); tiff.append(char((tag >> 8) & 0xFF));
            tiff.append(char(type & 0xFF)); tiff.append(char((type >> 8) & 0xFF));
            tiff.append(char(count & 0xFF));
            tiff.append(char((count >> 8) & 0xFF));
            tiff.append(char((count >> 16) & 0xFF));
            tiff.append(char((count >> 24) & 0xFF));
            tiff.append(char(valOff & 0xFF));
            tiff.append(char((valOff >> 8) & 0xFF));
            tiff.append(char((valOff >> 16) & 0xFF));
            tiff.append(char((valOff >> 24) & 0xFF));
            tiff.append(4, '\0');

            const QByteArray payload = QByteArray("Exif\0\0", 6) + tiff;
            const quint16 segLen = quint16(payload.size() + 2);
            evil.append(char((segLen >> 8) & 0xFF));
            evil.append(char(segLen & 0xFF));
            evil.append(payload);
            evil.append(char(0xFF)); evil.append(char(0xD9));
            return evil;
        };

        const QVector<QByteArray> payloads = {
            makeCraftedExif(0x829A, 5, 1, 0x7FFFFFFCu),       // Rational offset overflow
            makeCraftedExif(0x010F, 2, 0xFFFFFFF0u, 16u),     // Negative int(count) cast
            makeCraftedExif(0x010F, 2, 0x7FFFFFFFu, 16u),     // pos + count signed overflow
            makeCraftedExif(0x8769, 4, 1, 8u),                // Self-referential ExifSubIFD pointer
            makeCraftedExif(0x010F, 2, 10u, 16u, 0x7FFFFFF0u) // Out-of-bounds IFD0 offset
        };

        for (int i = 0; i < payloads.size(); ++i) {
            const QString evilPath = m_picturesDir + QStringLiteral("/evil_%1.jpg").arg(i);
            QFile f(evilPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(payloads[i]);
            f.close();

            const QVariantMap parsed = ExifParser::readExif(evilPath);
            QVERIFY(parsed.isEmpty());
        }
    }

private:
    QString m_picturesDir;
    QString m_downloadsDir;
};

int main(int argc, char *argv[])
{
    QTemporaryDir sandbox;
    if (!sandbox.isValid())
        return 1;

    const QString root = sandbox.path();
    const QString homeDir = root + QStringLiteral("/home");
    const QString configDir = root + QStringLiteral("/config");
    const QString dataDir = root + QStringLiteral("/data");
    const QString picturesDir = homeDir + QStringLiteral("/Pictures");
    const QString downloadsDir = homeDir + QStringLiteral("/Downloads");

    QDir().mkpath(picturesDir);
    QDir().mkpath(downloadsDir);
    QDir().mkpath(configDir);
    QDir().mkpath(dataDir);

    {
        QFile userDirs(configDir + QStringLiteral("/user-dirs.dirs"));
        if (userDirs.open(QIODevice::WriteOnly)) {
            userDirs.write("XDG_PICTURES_DIR=\"$HOME/Pictures\"\n"
                           "XDG_DOWNLOAD_DIR=\"$HOME/Downloads\"\n");
        }
    }

    qputenv("HOME", homeDir.toUtf8());
    qputenv("XDG_CONFIG_HOME", configDir.toUtf8());
    qputenv("XDG_DATA_HOME", dataDir.toUtf8());
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("offscreen"));

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("cutie-photos"));
    app.setOrganizationName(QStringLiteral("Cutie"));

    TstCutiePhotos testSuite(picturesDir, downloadsDir);
    return QTest::qExec(&testSuite, argc, argv);
}

#include "tst_cutie_photos.moc"
