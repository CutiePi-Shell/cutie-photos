#include "exifparser.h"

#include <QFile>
#include <QImageReader>
#include <QVariantList>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

// Read 16-bit and 32-bit unsigned integers in either big- or little-endian byte order.
quint16 readU16(const uchar *data, int offset, bool littleEndian)
{
    if (littleEndian)
        return quint16(data[offset]) | (quint16(data[offset + 1]) << 8);
    return (quint16(data[offset]) << 8) | quint16(data[offset + 1]);
}

quint32 readU32(const uchar *data, int offset, bool littleEndian)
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

QString readAscii(const uchar *tiff, int tiffLen, quint32 count, quint32 valueOffset, int entryOffset)
{
    if (count == 0)
        return {};
    int pos = (count <= 4) ? (entryOffset + 8) : int(valueOffset);
    if (pos < 0 || pos + int(count) > tiffLen)
        return {};
    QByteArray raw(reinterpret_cast<const char *>(tiff + pos), int(count));
    int nul = raw.indexOf('\0');
    if (nul >= 0)
        raw.truncate(nul);
    return QString::fromLatin1(raw).trimmed();
}

double readRational(const uchar *tiff, int tiffLen, quint32 offset, bool littleEndian, bool &ok)
{
    ok = false;
    if (int(offset) < 0 || int(offset) + 8 > tiffLen)
        return 0.0;
    quint32 num = readU32(tiff, int(offset), littleEndian);
    quint32 den = readU32(tiff, int(offset) + 4, littleEndian);
    if (den == 0)
        return 0.0;
    ok = true;
    return double(num) / double(den);
}

void parseIfd(const uchar *tiff, int tiffLen, int ifdOffset, bool littleEndian,
              QVariantMap &out, int &exifSubIfdOffset)
{
    if (ifdOffset < 0 || ifdOffset + 2 > tiffLen)
        return;

    const quint16 entryCount = readU16(tiff, ifdOffset, littleEndian);
    for (quint16 i = 0; i < entryCount; ++i) {
        const int entryOff = ifdOffset + 2 + i * 12;
        if (entryOff + 12 > tiffLen)
            break;

        const quint16 tag = readU16(tiff, entryOff, littleEndian);
        const quint16 type = readU16(tiff, entryOff + 2, littleEndian);
        const quint32 count = readU32(tiff, entryOff + 4, littleEndian);
        const quint32 valOff = readU32(tiff, entryOff + 8, littleEndian);

        switch (tag) {
        case 0x010F: // Camera Make
            if (type == 2)
                out.insert(QStringLiteral("make"), readAscii(tiff, tiffLen, count, valOff, entryOff));
            break;
        case 0x0110: // Camera Model
            if (type == 2)
                out.insert(QStringLiteral("model"), readAscii(tiff, tiffLen, count, valOff, entryOff));
            break;
        case 0x8769: // Exif SubIFD pointer
            exifSubIfdOffset = int(valOff);
            break;
        case 0x829A: // ExposureTime (shutter speed)
            if (type == 5) {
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
            if (type == 5) {
                bool ok = false;
                const double f = readRational(tiff, tiffLen, valOff, littleEndian, ok);
                if (ok && f > 0.0)
                    out.insert(QStringLiteral("aperture"), QStringLiteral("f/%1").arg(QString::number(f, 'f', 1)));
            }
            break;
        case 0x8827: // ISOSpeedRatings
            if (type == 3) {
                const quint16 iso = readU16(tiff, entryOff + 8, littleEndian);
                if (iso > 0)
                    out.insert(QStringLiteral("iso"), QStringLiteral("ISO %1").arg(iso));
            }
            break;
        case 0x9003: // DateTimeOriginal
            if (type == 2)
                out.insert(QStringLiteral("dateTaken"), readAscii(tiff, tiffLen, count, valOff, entryOff));
            break;
        case 0x920A: // FocalLength
            if (type == 5) {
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
    const int len = bytes.size();

    // Check JPEG SOI marker (FF D8)
    if (len < 12 || data[0] != 0xFF || data[1] != 0xD8)
        return result;

    int pos = 2;
    while (pos + 4 <= len) {
        if (data[pos] != 0xFF)
            break;
        const uchar marker = data[pos + 1];
        if (marker == 0xDA || marker == 0xD9) // SOS or EOI
            break;

        const quint16 segLen = readU16(data, pos + 2, false);
        if (segLen < 2 || pos + 2 + segLen > len)
            break;

        // APP1 segment starting with "Exif\0\0"
        if (marker == 0xE1 && segLen > 16
            && bytes.mid(pos + 4, 6) == QByteArray("Exif\0\0", 6)) {
            const uchar *tiff = data + pos + 10;
            const int tiffLen = segLen - 8;

            bool littleEndian = false;
            if (tiff[0] == 'I' && tiff[1] == 'I')
                littleEndian = true;
            else if (tiff[0] == 'M' && tiff[1] == 'M')
                littleEndian = false;
            else
                break;

            const int ifd0Offset = int(readU32(tiff, 4, littleEndian));
            int exifSubIfd = -1;
            parseIfd(tiff, tiffLen, ifd0Offset, littleEndian, result, exifSubIfd);
            if (exifSubIfd > 0) {
                int unused = -1;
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
