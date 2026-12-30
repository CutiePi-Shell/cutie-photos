#ifndef EXIFPARSER_H
#define EXIFPARSER_H

#include <QImage>
#include <QString>
#include <QVariantMap>

// Lightweight, dependency-free JPEG EXIF & RGB histogram reader.
namespace ExifParser {

// Reads basic camera EXIF tags (make, model, ISO, shutter, aperture, focal length, dateTaken).
// Returns an empty/partial map for non-JPEG images or photos without EXIF metadata.
QVariantMap readExif(const QString &filePath);

// Computes a 64-bin normalized RGB histogram (arrays "r", "g", "b" with values 0.0..1.0).
QVariantMap computeHistogram(const QString &filePath);
QVariantMap computeHistogram(const QImage &image);

} // namespace ExifParser

#endif // EXIFPARSER_H
