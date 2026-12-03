#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <atomic>

#include "track.h"

// What ffprobe says about a file, and how it goes onto an iPod. The rules are
// omapod-folio's: what the iPod plays goes on as it is, the rest becomes
// 256 kbps AAC, with its tags and artwork.
namespace Media {

struct Probe {
    bool ok = false;
    QString codec;
    QString profile;
    QString formatName;
    int sampleRate = 0;
    int channels = 0;
    int bits = 0;
    double duration = 0;
    int bitrate = 0;  // kbps
    int artStream = -1;
    QHash<QString, QString> tags;
};

enum class Mode { Copy, Remux, Convert };

struct Plan {
    Mode mode = Mode::Copy;
    QString fileType;
};

extern const QStringList musicExtensions;

bool isMusicFile(const QString &path);
// The music among `paths`, folders gone through in name order.
QStringList musicFiles(const QStringList &paths);

Probe probe(const QString &path);
Probe parseProbe(const QByteArray &ffprobeJson);
Track describe(const QString &path, const Probe &probe);
// False with a reason when it isn't something the iPod can take. Without
// `lossless` (the first two shuffles), Apple Lossless and AIFF become AAC.
bool plan(const QString &path, const Probe &probe, Plan *out, QString *error, bool lossless = true);
bool convert(const QString &path, const Probe &probe, Mode mode, const QString &out, QString *error,
             const std::atomic<bool> *cancel = nullptr);
// The track's own picture, or one beside it named like a cover.
QByteArray artwork(const QString &path, const Probe &probe);

// Songs count as the same when their title, artist and album match, ignoring
// case, and their lengths are within two seconds.
QString sameSongKey(const QString &title, const QString &artist, const QString &album);

bool toolsPresent(QString *missing);
}
