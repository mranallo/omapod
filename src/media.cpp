#include "media.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>

namespace Media {

const QStringList musicExtensions = {
    "mp3", "m4a", "m4b", "m4p", "aac", "alac", "flac", "ogg", "oga", "opus", "wav", "aif", "aiff",
    "aifc", "wma", "ape", "wv", "mpc", "tta", "dsf", "dff", "mka",
};

namespace {
const QStringList coverNames = {"cover", "folder", "front", "albumart"};

// Runs a tool to the end, stopping it early when asked to cancel.
bool run(const QString &program, const QStringList &args, QByteArray *out, QByteArray *err,
         const std::atomic<bool> *cancel = nullptr, int timeoutMs = 10 * 60 * 1000)
{
    QProcess process;
    process.start(program, args);
    if (!process.waitForStarted(5000)) {
        if (err)
            *err = QStringLiteral("%1 isn't installed").arg(program).toUtf8();
        return false;
    }
    process.closeWriteChannel();
    int waited = 0;
    QByteArray collected;
    while (!process.waitForFinished(100)) {
        collected += process.readAllStandardOutput();
        waited += 100;
        if ((cancel && cancel->load()) || waited > timeoutMs) {
            process.kill();
            process.waitForFinished(2000);
            if (err)
                *err = "stopped";
            return false;
        }
    }
    collected += process.readAllStandardOutput();
    if (out)
        *out = collected;
    if (err)
        *err = process.readAllStandardError();
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

QString lastLine(const QByteArray &text, const QString &fallback)
{
    const QStringList lines = QString::fromUtf8(text).trimmed().split('\n', Qt::SkipEmptyParts);
    return lines.isEmpty() ? fallback : lines.last().trimmed();
}

QString first(const QHash<QString, QString> &tags, std::initializer_list<const char *> keys)
{
    for (const char *key : keys) {
        const QString value = tags.value(QLatin1String(key));
        if (!value.isEmpty())
            return value;
    }
    return {};
}

std::pair<int, int> numberPair(const QString &text)
{
    static const QRegularExpression pair(R"(^\s*(\d+)\s*(?:/\s*(\d+))?)");
    const auto match = pair.match(text);
    if (!match.hasMatch())
        return {0, 0};
    return {match.captured(1).toInt(), match.captured(2).toInt()};
}
}

bool isMusicFile(const QString &path)
{
    return musicExtensions.contains(QFileInfo(path).suffix().toLower());
}

QStringList musicFiles(const QStringList &paths)
{
    QStringList out;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        if (info.isDir() && !info.isSymLink()) {
            QStringList found;
            QDirIterator it(path, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString file = it.next();
                if (file.contains(QLatin1String("/.")))
                    continue;
                if (isMusicFile(file))
                    found.append(file);
            }
            // Folder order, so an album goes on track by track.
            std::sort(found.begin(), found.end(), [](const QString &a, const QString &b) {
                return QString::compare(a, b, Qt::CaseInsensitive) < 0;
            });
            out += found;
        } else if (info.isFile()) {
            out.append(info.absoluteFilePath());
        }
    }
    out.removeDuplicates();
    return out;
}

Probe parseProbe(const QByteArray &json)
{
    Probe probe;
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    if (root.isEmpty())
        return probe;
    const QJsonObject format = root.value("format").toObject();
    const QJsonArray streams = root.value("streams").toArray();

    auto collectTags = [&probe](const QJsonObject &tags) {
        for (auto it = tags.begin(); it != tags.end(); ++it) {
            QString key = it.key().toLower();
            key.replace(' ', '_');
            const QString value = it.value().toVariant().toString().trimmed();
            if (!probe.tags.contains(key) && !value.isEmpty())
                probe.tags.insert(key, value);
        }
    };
    collectTags(format.value("tags").toObject());

    bool foundAudio = false;
    for (const QJsonValue &value : streams) {
        const QJsonObject stream = value.toObject();
        collectTags(stream.value("tags").toObject());
        const QString type = stream.value("codec_type").toString();
        if (type == "audio" && !foundAudio) {
            foundAudio = true;
            probe.codec = stream.value("codec_name").toString();
            probe.profile = stream.value("profile").toString();
            probe.sampleRate = stream.value("sample_rate").toString().toInt();
            probe.channels = stream.value("channels").toInt();
            probe.bits = stream.value("bits_per_raw_sample").toString().toInt();
            if (!probe.bits)
                probe.bits = stream.value("bits_per_sample").toInt();
            probe.bitrate = static_cast<int>(stream.value("bit_rate").toString().toDouble() / 1000);
        } else if (type == "video" && probe.artStream < 0
                   && stream.value("disposition").toObject().value("attached_pic").toInt() == 1) {
            probe.artStream = stream.value("index").toInt();
        }
    }
    probe.formatName = format.value("format_name").toString();
    probe.duration = format.value("duration").toString().toDouble();
    if (!probe.bitrate)
        probe.bitrate = static_cast<int>(format.value("bit_rate").toString().toDouble() / 1000);
    probe.ok = foundAudio;
    return probe;
}

Probe probe(const QString &path)
{
    QByteArray out;
    if (!run("ffprobe", {"-v", "error", "-print_format", "json", "-show_format", "-show_streams", path}, &out,
             nullptr, nullptr, 60000))
        return {};
    return parseProbe(out);
}

Track describe(const QString &path, const Probe &probe)
{
    const auto &tags = probe.tags;
    Track track;
    auto [number, count] = numberPair(first(tags, {"track", "tracknumber"}));
    auto [disc, discs] = numberPair(first(tags, {"disc", "discnumber"}));
    if (!count)
        count = numberPair(first(tags, {"tracktotal", "totaltracks"})).first;
    if (!discs)
        discs = numberPair(first(tags, {"disctotal", "totaldiscs"})).first;
    static const QRegularExpression yearPattern(R"(\d{4})");
    const auto year = yearPattern.match(first(tags, {"date", "year", "originaldate", "original_year"}));

    track.title = first(tags, {"title"});
    if (track.title.isEmpty())
        track.title = QFileInfo(path).completeBaseName();
    track.artist = first(tags, {"artist", "album_artist", "albumartist"});
    track.album = first(tags, {"album"});
    track.albumArtist = first(tags, {"album_artist", "albumartist"});
    track.genre = first(tags, {"genre"});
    track.composer = first(tags, {"composer"});
    track.comment = first(tags, {"comment"});
    track.sortArtist = first(tags, {"sort_artist", "artist-sort", "artistsort"});
    track.sortAlbum = first(tags, {"sort_album", "album-sort", "albumsort"});
    track.sortAlbumArtist = first(tags, {"sort_album_artist", "albumartistsort"});
    track.sortTitle = first(tags, {"sort_name", "title-sort", "titlesort"});
    track.year = year.hasMatch() ? year.captured().toInt() : 0;
    track.trackNumber = number;
    track.trackCount = count;
    track.discNumber = disc;
    track.discCount = discs;
    track.lengthMs = static_cast<int>(probe.duration * 1000);
    const QString compilation = first(tags, {"compilation", "tcmp", "cpil"}).toLower();
    track.compilation = compilation == "1" || compilation == "true" || compilation == "yes";
    const QString genre = track.genre.toLower();
    track.mediaType = QFileInfo(path).suffix().toLower() == "m4b" || genre == "audiobook" || genre == "audiobooks"
                          ? MediaType::Audiobook
                          : MediaType::Audio;
    track.sampleRate = probe.sampleRate;
    track.bitrate = probe.bitrate;
    return track;
}

bool isLossless(const Probe &probe)
{
    static const QStringList codecs = {"flac", "alac", "ape", "wavpack", "tta", "mlp", "truehd", "shorten", "tak"};
    return codecs.contains(probe.codec) || probe.codec.startsWith(QLatin1String("pcm_"))
           || probe.codec.startsWith(QLatin1String("dsd_"));
}

bool plan(const QString &path, const Probe &probe, Plan *out, QString *error, bool lossless)
{
    if (!probe.ok) {
        *error = QStringLiteral("Not a music file");
        return false;
    }
    const QString ext = QFileInfo(path).suffix().toLower();
    const QString &codec = probe.codec;
    const QString aac = QStringLiteral("AAC audio file");
    const QString appleLossless = QStringLiteral("Apple Lossless audio file");
    // Bought from iTunes: copied as it is, never converted.
    if (ext == "m4p") {
        *out = {Mode::Copy, QStringLiteral("Protected AAC audio file")};
        return true;
    }
    // Lossless music the iPod doesn't play as it is (FLAC, high resolution,
    // more than 16 bits) stays lossless where it can: Apple Lossless at CD
    // depth, the most an iPod plays. Without that, the best AAC it plays.
    const bool asIs = probe.sampleRate <= 48000 && probe.bits <= 16 && probe.channels <= 2;
    if (isLossless(probe)) {
        if (asIs && codec == "alac" && lossless) {
            *out = {ext == "m4a" ? Mode::Copy : Mode::Remux, appleLossless};
            return true;
        }
        if (asIs && codec == "pcm_s16le" && ext == "wav") {
            *out = {Mode::Copy, QStringLiteral("WAV audio file")};
            return true;
        }
        if (asIs && codec == "pcm_s16be" && (ext == "aif" || ext == "aiff") && lossless) {
            *out = {Mode::Copy, QStringLiteral("AIFF audio file")};
            return true;
        }
        *out = lossless ? Plan{Mode::Convert, appleLossless, Target::AppleLossless}
                        : Plan{Mode::Convert, aac, Target::BestAac};
        return true;
    }
    if (probe.sampleRate > 48000) {
        *out = {Mode::Convert, aac};
        return true;
    }
    if (codec == "mp3" && ext == "mp3") {
        *out = {Mode::Copy, QStringLiteral("MPEG audio file")};
        return true;
    }
    if (codec == "aac" && probe.formatName.contains("mp4")) {
        // HE-AAC: the older iPods don't play it.
        if (!probe.profile.isEmpty() && probe.profile != "LC") {
            *out = {Mode::Convert, aac};
            return true;
        }
        *out = {(ext == "m4a" || ext == "m4b") ? Mode::Copy : Mode::Remux, aac};
        return true;
    }
    if (codec == "aac") {
        *out = {Mode::Remux, aac};
        return true;
    }
    *out = {Mode::Convert, aac};
    return true;
}

QStringList convertArguments(const QString &path, const Probe &probe, const Plan &plan, const QString &out)
{
    QStringList args{"-nostdin", "-v", "error", "-y", "-i", path, "-map", "0:a:0", "-vn", "-map_metadata", "0"};
    if (plan.mode == Mode::Remux) {
        args << "-c:a" << "copy";
    } else {
        // iPods play up to 48 kHz; 88.2 and 176.4 kHz go down to 44.1.
        const int rate = probe.sampleRate > 48000 ? (probe.sampleRate % 44100 == 0 ? 44100 : 48000) : 0;
        if (plan.target == Target::AppleLossless) {
            // 16 bits, dithered down from more.
            QString resample = QStringLiteral("aresample=osf=s16p:dither_method=triangular");
            if (rate)
                resample += QStringLiteral(":osr=%1").arg(rate);
            args << "-c:a" << "alac" << "-af" << resample;
        } else {
            args << "-c:a" << "aac" << "-b:a" << (plan.target == Target::BestAac ? "320k" : "256k");
            if (rate)
                args << "-ar" << QString::number(rate);
        }
        if (probe.channels > 2)
            args << "-ac" << "2";
    }
    args << "-movflags" << "+faststart" << "-f" << "ipod" << out;
    return args;
}

bool convert(const QString &path, const Probe &probe, const Plan &plan, const QString &out, QString *error,
             const std::atomic<bool> *cancel)
{
    QByteArray err;
    if (!run("ffmpeg", convertArguments(path, probe, plan, out), nullptr, &err, cancel)) {
        QFile::remove(out);
        *error = lastLine(err, QStringLiteral("ffmpeg failed"));
        return false;
    }
    return true;
}

QByteArray artwork(const QString &path, const Probe &probe)
{
    if (probe.artStream >= 0) {
        QByteArray png;
        if (run("ffmpeg",
                {"-nostdin", "-v", "error", "-i", path, "-map", QStringLiteral("0:%1").arg(probe.artStream),
                 "-frames:v", "1", "-vf", "scale='min(600,iw)':-2", "-f", "image2pipe", "-c:v", "png", "-"},
                &png, nullptr, nullptr, 60000)
            && !png.isEmpty())
            return png;
    }
    const QDir folder = QFileInfo(path).dir();
    const QStringList pictures =
        folder.entryList({"*.jpg", "*.jpeg", "*.png", "*.JPG", "*.JPEG", "*.PNG"}, QDir::Files, QDir::Name);
    for (const QString &want : coverNames) {
        for (const QString &name : pictures) {
            const QString stem = QFileInfo(name).completeBaseName().toLower();
            if (stem == want || (want == "albumart" && stem.startsWith(want))) {
                QFile file(folder.filePath(name));
                if (file.open(QIODevice::ReadOnly))
                    return file.readAll();
            }
        }
    }
    return {};
}

QString sameSongKey(const QString &title, const QString &artist, const QString &album)
{
    return title.trimmed().toCaseFolded() + QChar(0x1f) + artist.trimmed().toCaseFolded() + QChar(0x1f)
           + album.trimmed().toCaseFolded();
}

bool toolsPresent(QString *missing)
{
    for (const char *tool : {"ffmpeg", "ffprobe"}) {
        if (QStandardPaths::findExecutable(QLatin1String(tool)).isEmpty()) {
            if (missing)
                *missing = QLatin1String(tool);
            return false;
        }
    }
    return true;
}
}
