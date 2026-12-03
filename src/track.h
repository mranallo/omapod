#pragma once

#include <QMetaType>
#include <QString>
#include <QVector>

// libgpod's media types, as the iPod's database stores them.
namespace MediaType {
constexpr quint32 Audio = 0x0001;
constexpr quint32 Movie = 0x0002;
constexpr quint32 Podcast = 0x0004;
constexpr quint32 Audiobook = 0x0008;
constexpr quint32 MusicVideo = 0x0020;
constexpr quint32 TvShow = 0x0040;
constexpr quint32 VideoMask = Movie | MusicVideo | TvShow;
}

// One song (or audiobook, podcast, video) on an iPod: what the database knows
// about it. The same shape carries a file's tags on the way in.
struct Track {
    quint64 dbid = 0;
    QString title;
    QString artist;
    QString album;
    QString albumArtist;
    QString genre;
    QString composer;
    QString comment;
    QString fileType;
    QString sortArtist;
    QString sortAlbum;
    QString sortAlbumArtist;
    QString sortTitle;
    int year = 0;
    int trackNumber = 0;
    int trackCount = 0;
    int discNumber = 0;
    int discCount = 0;
    int lengthMs = 0;
    qint64 size = 0;
    int bitrate = 0;
    int sampleRate = 0;
    int plays = 0;
    int rating = 0;
    qint64 added = 0;
    quint32 mediaType = MediaType::Audio;
    bool compilation = false;
    bool hasArtwork = false;

    bool isAudiobook() const { return mediaType & MediaType::Audiobook; }
    bool isPodcast() const { return mediaType & MediaType::Podcast; }
    bool isVideo() const { return mediaType & MediaType::VideoMask; }
    bool isMusic() const { return !isAudiobook() && !isPodcast() && !isVideo(); }
    // The album's artist, as the iPod groups albums.
    QString albumOwner() const { return albumArtist.isEmpty() ? artist : albumArtist; }
};

// A playlist the user made. Its id is the iPod's own 64-bit playlist id, so
// it survives being written and read back.
struct Playlist {
    quint64 id = 0;
    QString name;
    QVector<quint64> tracks;

    bool operator==(const Playlist &other) const
    {
        return id == other.id && name == other.name && tracks == other.tracks;
    }
};

struct DeviceInfo {
    QString name;
    QString model;
    QString generation;
    QString modelNumber;
    QString serial;
    double capacityGb = 0;
    bool artwork = false;
    // An iPod shuffle: no screen, and it plays what its iTunesSD lists.
    bool shuffle = false;
    // The first two shuffles play every song in one list: no playlists, and
    // no Apple Lossless or AIFF.
    bool playlists = true;
    bool lossless = true;
};

// The order songs are listed in, and the order an iPod shuffle plays them
// when it isn't shuffling: by artist ("The Beatles" under B), album, disc and
// track.
namespace Order {
inline QString folded(const QString &text)
{
    return text.trimmed().toCaseFolded();
}

inline QString artistKey(const QString &artist)
{
    QString key = folded(artist);
    if (key.startsWith(QLatin1String("the ")))
        key = key.mid(4);
    return key;
}

inline QString songKey(const Track &t)
{
    const QString artist = artistKey(t.sortArtist.isEmpty() ? t.albumOwner() : t.sortArtist);
    const QString album = folded(t.sortAlbum.isEmpty() ? t.album : t.sortAlbum);
    return artist + QChar(0x1f) + album + QChar(0x1f)
           + QStringLiteral("%1%2").arg(t.discNumber, 3, 10, QChar('0')).arg(t.trackNumber, 4, 10, QChar('0'))
           + folded(t.sortTitle.isEmpty() ? t.title : t.sortTitle);
}

// The order within one album: disc, then track, whoever the artist.
inline QString albumKey(const Track &t)
{
    return QStringLiteral("%1%2").arg(qMax(1, t.discNumber), 3, 10, QChar('0')).arg(t.trackNumber, 4, 10, QChar('0'))
           + folded(t.sortTitle.isEmpty() ? t.title : t.sortTitle);
}
}

Q_DECLARE_METATYPE(Track)
Q_DECLARE_METATYPE(Playlist)
Q_DECLARE_METATYPE(DeviceInfo)
