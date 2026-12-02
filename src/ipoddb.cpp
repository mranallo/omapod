// libgpod and GLib come first: GLib's headers use `signals` as a name, which
// Qt's headers would have turned into a keyword.
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>
#include <gpod/itdb.h>

#include "ipoddb.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <unistd.h>

namespace {
QString fromGlib(const gchar *text)
{
    if (!text || !*text)
        return {};
    // Old databases don't always hold valid UTF-8.
    gchar *valid = g_utf8_make_valid(text, -1);
    const QString out = QString::fromUtf8(valid);
    g_free(valid);
    return out;
}

gchar *toGlib(const QString &text)
{
    return text.isEmpty() ? nullptr : g_strdup(text.toUtf8().constData());
}

QString takeError(GError **error, const QString &fallback)
{
    const QString message = *error && (*error)->message ? QString::fromUtf8((*error)->message) : fallback;
    g_clear_error(error);
    return message;
}

bool isUserPlaylist(Itdb_Playlist *playlist)
{
    return !itdb_playlist_is_mpl(playlist) && !itdb_playlist_is_podcasts(playlist) && !playlist->is_spl;
}
}

IpodDb::~IpodDb()
{
    close();
}

bool IpodDb::initialize(const QString &folder, const QString &modelNumber, const QString &name, QString *error)
{
    GError *gerror = nullptr;
    QDir().mkpath(folder);
    if (!itdb_init_ipod(folder.toUtf8().constData(), modelNumber.isEmpty() ? nullptr : modelNumber.toUtf8().constData(),
                        name.toUtf8().constData(), &gerror)) {
        if (error)
            *error = takeError(&gerror, QStringLiteral("Couldn't set up the iPod"));
        return false;
    }
    return true;
}

bool IpodDb::open(const QString &mountpoint, QString *error)
{
    close();
    GError *gerror = nullptr;
    m_db = itdb_parse(QFile::encodeName(mountpoint).constData(), &gerror);
    if (!m_db) {
        if (error)
            *error = takeError(&gerror, QStringLiteral("Couldn't read the iPod's database"));
        return false;
    }
    m_mountpoint = mountpoint;
    index();
    return true;
}

void IpodDb::close()
{
    if (m_db)
        itdb_free(m_db);
    m_db = nullptr;
    m_byId.clear();
    m_mountpoint.clear();
}

void IpodDb::index()
{
    m_byId.clear();
    for (GList *l = m_db->tracks; l; l = l->next) {
        auto *track = static_cast<Itdb_Track *>(l->data);
        m_byId.insert(track->dbid, track);
    }
}

DeviceInfo IpodDb::device() const
{
    DeviceInfo info;
    if (!m_db)
        return info;
    info.name = name();
    const Itdb_IpodInfo *ipod = m_db->device ? itdb_device_get_ipod_info(m_db->device) : nullptr;
    if (ipod) {
        info.modelNumber = fromGlib(ipod->model_number);
        info.generation = fromGlib(itdb_info_get_ipod_generation_string(ipod->ipod_generation));
        info.model = fromGlib(itdb_info_get_ipod_model_name_string(ipod->ipod_model));
        info.capacityGb = ipod->capacity;
    }
    if (m_db->device) {
        gchar *serial = itdb_device_get_sysinfo(m_db->device, "pszSerialNumber");
        if (!serial)
            serial = itdb_device_get_sysinfo(m_db->device, "SerialNumber");
        if (!serial)
            serial = itdb_device_get_sysinfo(m_db->device, "FirewireGuid");
        info.serial = fromGlib(serial);
        g_free(serial);
        info.artwork = itdb_device_supports_artwork(m_db->device);
    }
    return info;
}

QString IpodDb::name() const
{
    Itdb_Playlist *mpl = m_db ? itdb_playlist_mpl(m_db) : nullptr;
    return mpl ? fromGlib(mpl->name) : QString();
}

void IpodDb::rename(const QString &name)
{
    Itdb_Playlist *mpl = m_db ? itdb_playlist_mpl(m_db) : nullptr;
    if (!mpl || name.trimmed().isEmpty())
        return;
    g_free(mpl->name);
    mpl->name = g_strdup(name.trimmed().toUtf8().constData());
}

Track IpodDb::describe(Itdb_Track *t) const
{
    Track track;
    track.dbid = t->dbid;
    track.title = fromGlib(t->title);
    track.artist = fromGlib(t->artist);
    track.album = fromGlib(t->album);
    track.albumArtist = fromGlib(t->albumartist);
    track.genre = fromGlib(t->genre);
    track.composer = fromGlib(t->composer);
    track.fileType = fromGlib(t->filetype);
    track.sortArtist = fromGlib(t->sort_artist);
    track.sortAlbum = fromGlib(t->sort_album);
    track.sortAlbumArtist = fromGlib(t->sort_albumartist);
    track.sortTitle = fromGlib(t->sort_title);
    track.year = t->year;
    track.trackNumber = t->track_nr;
    track.trackCount = t->tracks;
    track.discNumber = t->cd_nr;
    track.discCount = t->cds;
    track.lengthMs = t->tracklen;
    track.size = t->size;
    track.bitrate = t->bitrate;
    track.sampleRate = t->samplerate;
    track.plays = t->playcount;
    track.rating = t->rating;
    track.added = static_cast<qint64>(t->time_added);
    track.mediaType = t->mediatype ? t->mediatype : MediaType::Audio;
    track.compilation = t->compilation;
    track.hasArtwork = t->has_artwork == 0x01;
    return track;
}

QVector<Track> IpodDb::tracks() const
{
    QVector<Track> out;
    if (!m_db)
        return out;
    out.reserve(static_cast<int>(g_list_length(m_db->tracks)));
    for (GList *l = m_db->tracks; l; l = l->next)
        out.append(describe(static_cast<Itdb_Track *>(l->data)));
    return out;
}

QVector<Playlist> IpodDb::playlists() const
{
    QVector<Playlist> out;
    if (!m_db)
        return out;
    for (GList *l = m_db->playlists; l; l = l->next) {
        auto *pl = static_cast<Itdb_Playlist *>(l->data);
        if (!isUserPlaylist(pl))
            continue;
        Playlist playlist;
        playlist.id = pl->id;
        playlist.name = fromGlib(pl->name);
        for (GList *m = pl->members; m; m = m->next)
            playlist.tracks.append(static_cast<Itdb_Track *>(m->data)->dbid);
        out.append(playlist);
    }
    return out;
}

// Where the track's file is: the path the database gives, as it is on the
// disk, or libgpod's case-insensitive lookup when that isn't found.
QString IpodDb::fileOf(Itdb_Track *track) const
{
    if (!track->ipod_path || !*track->ipod_path)
        return {};
    QString relative = QString::fromUtf8(track->ipod_path);
    relative.replace(QLatin1Char(':'), QLatin1Char('/'));
    const QString path = QDir(m_mountpoint).filePath(relative.mid(relative.startsWith('/') ? 1 : 0));
    if (QFileInfo(path).isFile())
        return path;
    gchar *found = itdb_filename_on_ipod(track);
    const QString out = found ? QFile::decodeName(found) : QString();
    g_free(found);
    return out;
}

QString IpodDb::trackFile(quint64 dbid) const
{
    Itdb_Track *track = m_byId.value(dbid);
    return track ? fileOf(track) : QString();
}

Track IpodDb::addTrack(const Track &meta, const QString &file, const QByteArray &artwork, QString *error,
                       QString *warning)
{
    if (!m_db) {
        *error = QStringLiteral("The iPod isn't open");
        return {};
    }
    const QFileInfo info(file);
    if (!info.isFile()) {
        *error = QStringLiteral("The file is gone");
        return {};
    }

    Itdb_Track *t = itdb_track_new();
    t->title = toGlib(meta.title);
    t->artist = toGlib(meta.artist);
    t->album = toGlib(meta.album);
    t->albumartist = toGlib(meta.albumArtist);
    t->genre = toGlib(meta.genre);
    t->composer = toGlib(meta.composer);
    t->comment = toGlib(meta.comment);
    t->filetype = toGlib(meta.fileType);
    t->sort_artist = toGlib(meta.sortArtist);
    t->sort_album = toGlib(meta.sortAlbum);
    t->sort_albumartist = toGlib(meta.sortAlbumArtist);
    t->sort_title = toGlib(meta.sortTitle);
    t->year = meta.year;
    t->track_nr = meta.trackNumber;
    t->tracks = meta.trackCount;
    t->cd_nr = meta.discNumber;
    t->cds = meta.discCount;
    t->tracklen = meta.lengthMs;
    t->bitrate = meta.bitrate;
    t->samplerate = static_cast<guint16>(meta.sampleRate);
    t->samplerate2 = static_cast<float>(meta.sampleRate);
    t->compilation = meta.compilation ? 1 : 0;
    t->type1 = 0;
    t->type2 = meta.fileType.startsWith(QLatin1String("MPEG")) ? 1 : 0;
    t->size = static_cast<guint32>(info.size());
    t->mediatype = meta.mediaType ? meta.mediaType : MediaType::Audio;
    // An audiobook picks up where it was left, and stays out of shuffles.
    if (t->mediatype & MediaType::Audiobook) {
        t->remember_playback_position = 1;
        t->skip_when_shuffling = 1;
    }
    t->visible = 1;
    t->time_added = time(nullptr);
    t->time_modified = t->time_added;

    itdb_track_add(m_db, t, -1);
    itdb_playlist_add_track(itdb_playlist_mpl(m_db), t, -1);

    GError *gerror = nullptr;
    if (!itdb_cp_track_to_ipod(t, QFile::encodeName(file).constData(), &gerror)) {
        *error = takeError(&gerror, QStringLiteral("Couldn't copy it to the iPod"));
        itdb_playlist_remove_track(itdb_playlist_mpl(m_db), t);
        itdb_track_remove(t);
        return {};
    }

    if (!artwork.isEmpty() && m_db->device && itdb_device_supports_artwork(m_db->device)) {
        // libgpod keeps its own copy of the picture until the write.
        if (!itdb_track_set_thumbnails_from_data(t, reinterpret_cast<const guchar *>(artwork.constData()),
                                                 static_cast<gsize>(artwork.size())))
            *warning = QStringLiteral("Its artwork couldn't be read");
    }

    m_byId.insert(t->dbid, t);
    return describe(t);
}

QStringList IpodDb::removeTracks(const QList<quint64> &dbids)
{
    QStringList files;
    if (!m_db)
        return files;
    for (const quint64 dbid : dbids) {
        Itdb_Track *t = m_byId.take(dbid);
        if (!t)
            continue;
        const QString file = fileOf(t);
        if (!file.isEmpty())
            files.append(file);
        for (GList *p = m_db->playlists; p; p = p->next) {
            auto *pl = static_cast<Itdb_Playlist *>(p->data);
            // The podcasts list can hold a track twice; take every one.
            while (itdb_playlist_contains_track(pl, t))
                itdb_playlist_remove_track(pl, t);
        }
        itdb_track_remove(t);
    }
    return files;
}

void IpodDb::setPlaylists(const QVector<Playlist> &wanted)
{
    if (!m_db)
        return;

    QHash<quint64, Itdb_Playlist *> existing;
    for (GList *l = m_db->playlists; l; l = l->next) {
        auto *pl = static_cast<Itdb_Playlist *>(l->data);
        if (isUserPlaylist(pl))
            existing.insert(pl->id, pl);
    }

    QSet<quint64> keep;
    for (const Playlist &playlist : wanted)
        keep.insert(playlist.id);
    for (auto it = existing.begin(); it != existing.end();) {
        if (!keep.contains(it.key())) {
            itdb_playlist_remove(it.value());
            it = existing.erase(it);
        } else {
            ++it;
        }
    }

    for (const Playlist &playlist : wanted) {
        Itdb_Playlist *pl = existing.value(playlist.id);
        if (!pl) {
            pl = itdb_playlist_new(playlist.name.toUtf8().constData(), FALSE);
            // Keeps the id the app already knows it by.
            pl->id = playlist.id;
            itdb_playlist_add(m_db, pl, -1);
        } else {
            // Unlinked and appended again in turn, so they end in the wanted order.
            itdb_playlist_unlink(pl);
            itdb_playlist_add(m_db, pl, -1);
            if (fromGlib(pl->name) != playlist.name) {
                g_free(pl->name);
                pl->name = g_strdup(playlist.name.toUtf8().constData());
            }
        }
        while (pl->members)
            itdb_playlist_remove_track(pl, static_cast<Itdb_Track *>(pl->members->data));
        for (const quint64 dbid : playlist.tracks) {
            if (Itdb_Track *t = m_byId.value(dbid))
                itdb_playlist_add_track(pl, t, -1);
        }
    }
}

bool IpodDb::write(QString *error)
{
    if (!m_db) {
        *error = QStringLiteral("The iPod isn't open");
        return false;
    }
    GError *gerror = nullptr;
    if (!itdb_write(m_db, &gerror)) {
        *error = takeError(&gerror, QStringLiteral("Couldn't write the iPod's database"));
        return false;
    }
    // The iPod is often unplugged right after; make sure it's on its disk.
    sync();
    return true;
}

QImage IpodDb::artwork(quint64 dbid) const
{
    Itdb_Track *track = m_byId.value(dbid);
    if (!track || !itdb_track_has_thumbnails(track))
        return {};
    auto *pixbuf = static_cast<GdkPixbuf *>(itdb_track_get_thumbnail(track, -1, -1));
    if (!pixbuf)
        return {};
    const int width = gdk_pixbuf_get_width(pixbuf);
    const int height = gdk_pixbuf_get_height(pixbuf);
    const int stride = gdk_pixbuf_get_rowstride(pixbuf);
    const bool alpha = gdk_pixbuf_get_has_alpha(pixbuf);
    const QImage view(gdk_pixbuf_read_pixels(pixbuf), width, height, stride,
                      alpha ? QImage::Format_RGBA8888 : QImage::Format_RGB888);
    QImage image = view.copy();
    g_object_unref(pixbuf);
    return image;
}
