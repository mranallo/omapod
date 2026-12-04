#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <atomic>

#include "track.h"

// What ffprobe says about a file, and how it goes onto an iPod: what the iPod
// plays goes on as it is, and the rest is converted at the best the iPod can
// play, with its tags and artwork. Lossless music (FLAC and the like) becomes
// Apple Lossless, or 320 kbps AAC on an iPod without it; lossy music becomes
// 256 kbps AAC.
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
// What a conversion makes.
enum class Target { Aac, BestAac, AppleLossless };

struct Plan {
    Mode mode = Mode::Copy;
    QString fileType;
    Target target = Target::Aac;
};

extern const QStringList musicExtensions;

bool isMusicFile(const QString &path);
// The music among `paths`, folders gone through in name order.
QStringList musicFiles(const QStringList &paths);

Probe probe(const QString &path);
Probe parseProbe(const QByteArray &ffprobeJson);
Track describe(const QString &path, const Probe &probe);
// Whether the audio is stored without loss: FLAC, WAV, Apple Lossless…
bool isLossless(const Probe &probe);
// False with a reason when it isn't something the iPod can take. Without
// `lossless` (the first two shuffles), Apple Lossless and AIFF become AAC.
bool plan(const QString &path, const Probe &probe, Plan *out, QString *error, bool lossless = true);
// The ffmpeg arguments that turn `path` into `out` as planned.
QStringList convertArguments(const QString &path, const Probe &probe, const Plan &plan, const QString &out);
bool convert(const QString &path, const Probe &probe, const Plan &plan, const QString &out, QString *error,
             const std::atomic<bool> *cancel = nullptr);
// The track's own picture, or one beside it named like a cover.
QByteArray artwork(const QString &path, const Probe &probe);

// Songs count as the same when their title, artist and album match, ignoring
// case, and their lengths are within two seconds.
QString sameSongKey(const QString &title, const QString &artist, const QString &album);

bool toolsPresent(QString *missing);
}
