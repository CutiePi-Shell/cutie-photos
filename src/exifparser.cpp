#include "exifparser.h"

#include <QFile>
#include <QImageReader>
#include <QVariantList>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

// Read/write 16-bit and 32-bit unsigned integers in either big- or little-endian byte order.
quint16 readU16(const uchar *data, qint64 offset, bool littleEndian)
{
    if (littleEndian)
        return quint16(data[offset]) | (quint16(data[offset + 1]) << 8);
    return (quint16(data[offset]) << 8) | quint16(data[offset + 1]);
}

void writeU16(uchar *data, qint64 offset, quint16 value, bool littleEndian)
{
    if (littleEndian) {
        data[offset] = uchar(value & 0xFF);
        data[offset + 1] = uchar((value >> 8) & 0xFF);
    } else {
        data[offset] = uchar((value >> 8) & 0xFF);
        data[offset + 1] = uchar(value & 0xFF);
    }
}

quint32 readU32(const uchar *data, qint64 offset, bool littleEndian)
{
    if (littleEndian) {
        return quint32(data[offset])
            | (quint32(data[offset + 1]) << 8)
            | (quint32(data[offset + 2]) << 16)
            | (quint32(data[offset + 3]) << 24);
    }
    return (quint32(data[offset]) << 24)
        | (quint32(data[offset + 1]) << 16)
        | (quint32(data[offset + 2]) << 8)
        | quint32(data[offset + 3]);
}

void writeU32(uchar *data, qint64 offset, quint32 value, bool littleEndian)
{
    if (littleEndian) {
        data[offset] = uchar(value & 0xFF);
        data[offset + 1] = uchar((value >> 8) & 0xFF);
        data[offset + 2] = uchar((value >> 16) & 0xFF);
        data[offset + 3] = uchar((value >> 24) & 0xFF);
    } else {
        data[offset] = uchar((value >> 24) & 0xFF);
        data[offset + 1] = uchar((value >> 16) & 0xFF);
        data[offset + 2] = uchar((value >> 8) & 0xFF);
        data[offset + 3] = uchar(value & 0xFF);
    }
}

QString readAscii(const uchar *tiff, qint64 tiffLen, quint32 count, quint32 valueOffset, qint64 entryOffset)
{
    if (count == 0 || qint64(count) > tiffLen)
        return {};
    const qint64 pos = (count <= 4) ? (entryOffset + 8) : qint64(valueOffset);
    if (pos < 0 || pos > tiffLen - qint64(count))
        return {};
    QByteArray raw(reinterpret_cast<const char *>(tiff + pos), qsizetype(count));
    const qsizetype nul = raw.indexOf('\0');
    if (nul >= 0)
        raw.truncate(nul);
    return QString::fromLatin1(raw).trimmed();
}

double readRational(const uchar *tiff, qint64 tiffLen, quint32 offset, bool littleEndian, bool &ok)
{
    ok = false;
    const qint64 pos = qint64(offset);
    if (pos < 0 || tiffLen < 8 || pos > tiffLen - 8)
        return 0.0;
    const quint32 num = readU32(tiff, pos, littleEndian);
    const quint32 den = readU32(tiff, pos + 4, littleEndian);
    if (den == 0)
        return 0.0;
    ok = true;
    return double(num) / double(den);
}

void parseIfd(const uchar *tiff, qint64 tiffLen, qint64 ifdOffset, bool littleEndian,
              QVariantMap &out, qint64 &exifSubIfdOffset)
{
    if (ifdOffset < 0 || tiffLen < 2 || ifdOffset > tiffLen - 2)
        return;

    const quint16 entryCount = readU16(tiff, ifdOffset, littleEndian);
    for (quint16 i = 0; i < entryCount; ++i) {
        const qint64 entryOff = ifdOffset + 2 + qint64(i) * 12;
        if (entryOff < 0 || tiffLen < 12 || entryOff > tiffLen - 12)
            break;

        const quint16 tag = readU16(tiff, entryOff, littleEndian);
        const quint16 type = readU16(tiff, entryOff + 2, littleEndian);
        const quint32 count = readU32(tiff, entryOff + 4, littleEndian);
        const quint32 valOff = readU32(tiff, entryOff + 8, littleEndian);

        switch (tag) {
        case 0x010F: // Camera Make
            if (type == 2) {
                const QString s = readAscii(tiff, tiffLen, count, valOff, entryOff);
                if (!s.isEmpty())
                    out.insert(QStringLiteral("make"), s);
            }
            break;
        case 0x0110: // Camera Model
            if (type == 2) {
                const QString s = readAscii(tiff, tiffLen, count, valOff, entryOff);
                if (!s.isEmpty())
                    out.insert(QStringLiteral("model"), s);
            }
            break;
        case 0x8769: // Exif SubIFD pointer
            if ((type == 4 || type == 3) && count == 1)
                exifSubIfdOffset = qint64(valOff);
            break;
        case 0x829A: // ExposureTime (shutter speed)
            if (type == 5 && count >= 1) {
                bool ok = false;
                const double sec = readRational(tiff, tiffLen, valOff, littleEndian, ok);
                if (ok && sec > 0.0) {
                    if (sec < 1.0)
                        out.insert(QStringLiteral("shutter"), QStringLiteral("1/%1 s").arg(qRound(1.0 / sec)));
                    else
                        out.insert(QStringLiteral("shutter"), QStringLiteral("%1 s").arg(QString::number(sec, 'f', 1)));
                }
            }
            break;
        case 0x829D: // FNumber (aperture)
            if (type == 5 && count >= 1) {
                bool ok = false;
                const double f = readRational(tiff, tiffLen, valOff, littleEndian, ok);
                if (ok && f > 0.0)
                    out.insert(QStringLiteral("aperture"), QStringLiteral("f/%1").arg(QString::number(f, 'f', 1)));
            }
            break;
        case 0x8827: // ISOSpeedRatings
            if (type == 3 && count >= 1) {
                const quint16 iso = readU16(tiff, entryOff + 8, littleEndian);
                if (iso > 0)
                    out.insert(QStringLiteral("iso"), QStringLiteral("ISO %1").arg(iso));
            } else if (type == 4 && count >= 1 && valOff > 0) {
                out.insert(QStringLiteral("iso"), QStringLiteral("ISO %1").arg(valOff));
            }
            break;
        case 0x9003: // DateTimeOriginal
            if (type == 2) {
                const QString s = readAscii(tiff, tiffLen, count, valOff, entryOff);
                if (!s.isEmpty())
                    out.insert(QStringLiteral("dateTaken"), s);
            }
            break;
        case 0x0132: // DateTime fallback if DateTimeOriginal is absent
            if (type == 2 && !out.contains(QStringLiteral("dateTaken"))) {
                const QString s = readAscii(tiff, tiffLen, count, valOff, entryOff);
                if (!s.isEmpty())
                    out.insert(QStringLiteral("dateTaken"), s);
            }
            break;
        case 0x920A: // FocalLength
            if (type == 5 && count >= 1) {
                bool ok = false;
                const double mm = readRational(tiff, tiffLen, valOff, littleEndian, ok);
                if (ok && mm > 0.0)
                    out.insert(QStringLiteral("focalLength"), QStringLiteral("%1 mm").arg(QString::number(mm, 'f', 1)));
            }
            break;
        default:
            break;
        }
    }
}

void sanitizeIfdForReencode(uchar *tiff, qint64 tiffLen, qint64 ifdOffset, bool littleEndian,
                            int newWidth, int newHeight, qint64 &exifSubIfdOffset)
{
    if (ifdOffset < 0 || tiffLen < 2 || ifdOffset > tiffLen - 2)
        return;

    const quint16 entryCount = readU16(tiff, ifdOffset, littleEndian);
    for (quint16 i = 0; i < entryCount; ++i) {
        const qint64 entryOff = ifdOffset + 2 + qint64(i) * 12;
        if (entryOff < 0 || tiffLen < 12 || entryOff > tiffLen - 12)
            break;

        const quint16 tag = readU16(tiff, entryOff, littleEndian);
        const quint16 type = readU16(tiff, entryOff + 2, littleEndian);
        const quint32 count = readU32(tiff, entryOff + 4, littleEndian);

        if (tag == 0x0112 && type == 3 && count == 1) {
            // Normalize Orientation to 1 (top-left) since decoded pixels are already upright.
            writeU16(tiff, entryOff + 8, 1, littleEndian);
        } else if (tag == 0x8769 && (type == 4 || type == 3) && count == 1) {
            exifSubIfdOffset = qint64(readU32(tiff, entryOff + 8, littleEndian));
        } else if (tag == 0xA002 && newWidth > 0 && count == 1) {
            if (type == 3 && newWidth <= 65535)
                writeU16(tiff, entryOff + 8, quint16(newWidth), littleEndian);
            else if (type == 4)
                writeU32(tiff, entryOff + 8, quint32(newWidth), littleEndian);
        } else if (tag == 0xA003 && newHeight > 0 && count == 1) {
            if (type == 3 && newHeight <= 65535)
                writeU16(tiff, entryOff + 8, quint16(newHeight), littleEndian);
            else if (type == 4)
                writeU32(tiff, entryOff + 8, quint32(newHeight), littleEndian);
        }
    }
}

} // namespace

namespace ExifParser {

QVariantMap readExif(const QString &filePath)
{
    QVariantMap result;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
        return result;

    // Only read the first 128 KB; EXIF APP1 is always near the start of a JPEG.
    const QByteArray bytes = file.read(128 * 1024);
    const uchar *data = reinterpret_cast<const uchar *>(bytes.constData());
    const qint64 len = bytes.size();

    // Check JPEG SOI marker (FF D8)
    if (len < 12 || data[0] != 0xFF || data[1] != 0xD8)
        return result;

    qint64 pos = 2;
    while (pos <= len - 4) {
        if (data[pos] != 0xFF)
            break;
        while (pos + 1 < len && data[pos + 1] == 0xFF)
            ++pos;
        if (pos > len - 4)
            break;

        const uchar marker = data[pos + 1];
        if (marker == 0xDA || marker == 0xD9) // SOS or EOI
            break;

        const qint64 segLen = qint64(readU16(data, pos + 2, false));
        if (segLen < 2 || pos + 2 > len - segLen)
            break;

        // APP1 segment starting with "Exif\0\0"
        if (marker == 0xE1 && segLen >= 16
            && bytes.mid(pos + 4, 6) == QByteArray("Exif\0\0", 6)) {
            const uchar *tiff = data + pos + 10;
            const qint64 tiffLen = segLen - 8;

            bool littleEndian = false;
            if (tiff[0] == 'I' && tiff[1] == 'I')
                littleEndian = true;
            else if (tiff[0] == 'M' && tiff[1] == 'M')
                littleEndian = false;
            else
                break;

            const qint64 ifd0Offset = qint64(readU32(tiff, 4, littleEndian));
            qint64 exifSubIfd = -1;
            parseIfd(tiff, tiffLen, ifd0Offset, littleEndian, result, exifSubIfd);
            if (exifSubIfd > 0 && exifSubIfd != ifd0Offset) {
                qint64 unused = -1;
                parseIfd(tiff, tiffLen, exifSubIfd, littleEndian, result, unused);
            }
            break;
        }

        pos += 2 + segLen;
    }

    // Build a friendly combined camera string if make/model are present.
    const QString make = result.value(QStringLiteral("make")).toString();
    const QString model = result.value(QStringLiteral("model")).toString();
    if (!model.isEmpty()) {
        if (!make.isEmpty() && !model.startsWith(make, Qt::CaseInsensitive))
            result.insert(QStringLiteral("camera"), make + QLatin1Char(' ') + model);
        else
            result.insert(QStringLiteral("camera"), model);
    }

    return result;
}

QDateTime parseExifDateTime(const QString &exifDate)
{
    const QString trimmed = exifDate.trimmed();
    if (trimmed.isEmpty())
        return {};

    QDateTime dt = QDateTime::fromString(trimmed, QStringLiteral("yyyy:MM:dd HH:mm:ss"));
    if (!dt.isValid())
        dt = QDateTime::fromString(trimmed, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    return dt;
}

QByteArray extractExifSegment(const QString &filePath, int newWidth, int newHeight)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
        return {};

    const QByteArray bytes = file.read(128 * 1024);
    const uchar *data = reinterpret_cast<const uchar *>(bytes.constData());
    const qint64 len = bytes.size();
    if (len < 12 || data[0] != 0xFF || data[1] != 0xD8)
        return {};

    qint64 pos = 2;
    while (pos <= len - 4) {
        if (data[pos] != 0xFF)
            break;
        while (pos + 1 < len && data[pos + 1] == 0xFF)
            ++pos;
        if (pos > len - 4)
            break;

        const uchar marker = data[pos + 1];
        if (marker == 0xDA || marker == 0xD9)
            break;

        const qint64 segLen = qint64(readU16(data, pos + 2, false));
        if (segLen < 2 || pos + 2 > len - segLen)
            break;

        if (marker == 0xE1 && segLen >= 16
            && bytes.mid(pos + 4, 6) == QByteArray("Exif\0\0", 6)) {
            QByteArray segment = bytes.mid(pos, 2 + segLen);
            uchar *tiff = reinterpret_cast<uchar *>(segment.data()) + 10;
            const qint64 tiffLen = segLen - 8;

            bool littleEndian = false;
            if (tiff[0] == 'I' && tiff[1] == 'I')
                littleEndian = true;
            else if (tiff[0] == 'M' && tiff[1] == 'M')
                littleEndian = false;
            else
                return segment;

            const qint64 ifd0Offset = qint64(readU32(tiff, 4, littleEndian));
            qint64 exifSubIfd = -1;
            sanitizeIfdForReencode(tiff, tiffLen, ifd0Offset, littleEndian, newWidth, newHeight, exifSubIfd);
            if (exifSubIfd > 0 && exifSubIfd != ifd0Offset) {
                qint64 unused = -1;
                sanitizeIfdForReencode(tiff, tiffLen, exifSubIfd, littleEndian, newWidth, newHeight, unused);
            }
            return segment;
        }

        pos += 2 + segLen;
    }

    return {};
}

QByteArray injectExifSegment(const QByteArray &jpegBytes, const QByteArray &app1Segment)
{
    if (app1Segment.isEmpty() || jpegBytes.size() < 4)
        return jpegBytes;

    const uchar *data = reinterpret_cast<const uchar *>(jpegBytes.constData());
    const qint64 len = jpegBytes.size();
    if (data[0] != 0xFF || data[1] != 0xD8)
        return jpegBytes;

    // Place EXIF right after JFIF APP0 if APP0 is the first segment, otherwise right after SOI.
    qint64 insertPos = 2;
    if (len >= 6 && data[2] == 0xFF && data[3] == 0xE0) {
        const qint64 app0Len = qint64(readU16(data, 4, false));
        if (app0Len >= 2 && 4 + app0Len <= len)
            insertPos = 4 + app0Len;
    }

    QByteArray out;
    out.reserve(jpegBytes.size() + app1Segment.size());
    out.append(jpegBytes.constData(), insertPos);
    out.append(app1Segment);
    out.append(jpegBytes.constData() + insertPos, len - insertPos);
    return out;
}

QVariantMap computeHistogram(const QString &filePath)
{
    QImageReader reader(filePath);
    reader.setAutoTransform(true);
    // Decode a small thumbnail for fast histogram calculation.
    const QSize sz = reader.size();
    if (sz.isValid() && (sz.width() > 320 || sz.height() > 320))
        reader.setScaledSize(sz.scaled(320, 320, Qt::KeepAspectRatio));

    QImage img = reader.read();
    return computeHistogram(img);
}

QVariantMap computeHistogram(const QImage &image)
{
    constexpr int kBins = 64;
    int rBins[kBins] = {0};
    int gBins[kBins] = {0};
    int bBins[kBins] = {0};

    if (!image.isNull()) {
        QImage rgb = (image.format() == QImage::Format_ARGB32)
            ? image
            : image.convertToFormat(QImage::Format_ARGB32);

        const int w = rgb.width();
        const int h = rgb.height();
        for (int y = 0; y < h; ++y) {
            const QRgb *line = reinterpret_cast<const QRgb *>(rgb.constScanLine(y));
            for (int x = 0; x < w; ++x) {
                ++rBins[qRed(line[x]) >> 2];
                ++gBins[qGreen(line[x]) >> 2];
                ++bBins[qBlue(line[x]) >> 2];
            }
        }
    }

    int maxCount = 1;
    for (int i = 0; i < kBins; ++i)
        maxCount = std::max({maxCount, rBins[i], gBins[i], bBins[i]});

    QVariantList rList, gList, bList;
    rList.reserve(kBins);
    gList.reserve(kBins);
    bList.reserve(kBins);
    for (int i = 0; i < kBins; ++i) {
        rList.append(double(rBins[i]) / double(maxCount));
        gList.append(double(gBins[i]) / double(maxCount));
        bList.append(double(bBins[i]) / double(maxCount));
    }

    QVariantMap out;
    out.insert(QStringLiteral("r"), rList);
    out.insert(QStringLiteral("g"), gList);
    out.insert(QStringLiteral("b"), bList);
    return out;
}

} // namespace ExifParser
