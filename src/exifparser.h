#ifndef EXIFPARSER_H
#define EXIFPARSER_H

#include <QByteArray>
#include <QDateTime>
#include <QImage>
#include <QString>
#include <QVariantMap>

// Lightweight, dependency-free JPEG EXIF & RGB histogram reader/preserver.
namespace ExifParser {

// Reads basic camera EXIF tags (make, model, ISO, shutter, aperture, focal length, dateTaken).
// Returns an empty/partial map for non-JPEG images or photos without EXIF metadata.
QVariantMap readExif(const QString &filePath);

// Parses an EXIF DateTime string ("YYYY:MM:DD HH:MM:SS") into a local QDateTime.
QDateTime parseExifDateTime(const QString &exifDate);

// Extracts the JPEG APP1 EXIF segment (including FF E1 + length header) with IFD0 Orientation
// reset to 1 (upright) so re-encoded pixels are never double-rotated.
QByteArray extractExifSegment(const QString &filePath, int newWidth = 0, int newHeight = 0);

// Injects a previously extracted APP1 EXIF segment into an encoded JPEG byte stream.
QByteArray injectExifSegment(const QByteArray &jpegBytes, const QByteArray &app1Segment);

// Computes a 64-bin normalized RGB histogram (arrays "r", "g", "b" with values 0.0..1.0).
QVariantMap computeHistogram(const QString &filePath);
QVariantMap computeHistogram(const QImage &image);

} // namespace ExifParser

#endif // EXIFPARSER_H
