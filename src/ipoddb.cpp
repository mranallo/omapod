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
#include <QTemporaryDir>
#include <algorithm>
#include <sys/statvfs.h>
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

Itdb_IpodGeneration generationOf(Itdb_iTunesDB *db)
{
    const Itdb_IpodInfo *info = db && db->device ? itdb_device_get_ipod_info(db->device) : nullptr;
    return info ? info->ipod_generation : ITDB_IPOD_GENERATION_UNKNOWN;
}

// The iTunesSD of the first two shuffles: a header, then one fixed-size entry
// per song, in the order they play.
constexpr qint64 ShuffleHeader = 18;
constexpr qint64 ShuffleEntry = 558;
constexpr qint64 ShuffleVolume = 0x18;
constexpr qint64 ShufflePlayFlag = 0x22b;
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

namespace {
// libgpod reads the play counts a shuffle leaves (its iTunesStats) in the
// format of the model it takes the iPod to be, so it has to know the model
// before it parses, not after. A stand-in folder carries a SysInfo saying
// which, beside links to everything else, so reading the iPod writes nothing
// to it.
Itdb_iTunesDB *parseAs(const QString &mountpoint, const QByteArray &model, GError **error)
{
    const QByteArray path = QFile::encodeName(mountpoint);
    QTemporaryDir stage;
    gchar *found = itdb_get_control_dir(path.constData());
    const QString control = found ? QFile::decodeName(found) : QString();
    g_free(found);
    if (!stage.isValid() || control.isEmpty())
        return itdb_parse(path.constData(), error);

    const QString standIn = stage.filePath(QFileInfo(control).fileName());
    QDir().mkpath(standIn + "/Device");
    const auto entries = QDir(control).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo &entry : entries) {
        if (entry.fileName().compare(QLatin1String("Device"), Qt::CaseInsensitive) != 0) {
            QFile::link(entry.absoluteFilePath(), standIn + "/" + entry.fileName());
            continue;
        }
        const auto inside = QDir(entry.absoluteFilePath()).entryInfoList(QDir::Files | QDir::Hidden | QDir::System);
        for (const QFileInfo &file : inside)
            if (file.fileName().compare(QLatin1String("SysInfo"), Qt::CaseInsensitive) != 0)
                QFile::link(file.absoluteFilePath(), standIn + "/Device/" + file.fileName());
    }
    QFile sysinfo(standIn + "/Device/SysInfo");
    if (!sysinfo.open(QIODevice::WriteOnly) || sysinfo.write("ModelNumStr: " + model + "\n") < 0)
        return itdb_parse(path.constData(), error);
    sysinfo.close();

    Itdb_iTunesDB *db = itdb_parse(QFile::encodeName(stage.path()).constData(), error);
    if (db)
        itdb_set_mountpoint(db, path.constData());
    return db;
}

} // namespace

bool IpodDb::open(const QString &mountpoint, QString *error, int usbProduct)
{
    close();
    GError *gerror = nullptr;
    const QByteArray model = shuffleModel(mountpoint, usbProduct);
    m_db = model.isEmpty() ? itdb_parse(QFile::encodeName(mountpoint).constData(), &gerror)
                           : parseAs(mountpoint, model, &gerror);
    if (!m_db) {
        if (error)
            *error = takeError(&gerror, QStringLiteral("Couldn't read the iPod's database"));
        return false;
    }
    m_mountpoint = mountpoint;
    // libgpod saves it in the shuffle's SysInfo with the next write, as gtkpod
    // does, so every program that uses libgpod keeps its iTunesSD up to date
    // from then on.
    if (!model.isEmpty()) {
        itdb_device_set_sysinfo(m_db->device, "ModelNumStr", model.constData());
        m_identified = true;
    }
    index();
    return true;
}

// A shuffle keeps no SysInfo to say what it is, and libgpod writes the
// iTunesSD (the list a shuffle actually plays) only for an iPod it knows is a
// shuffle. The USB product id says which generation it is; the model of that
// generation nearest its size stands in. Empty when the iPod says what it is
// itself, or isn't a shuffle.
QByteArray IpodDb::shuffleModel(const QString &mountpoint, int usbProduct)
{
    Itdb_IpodGeneration generation;
    switch (usbProduct) {
    case 0x1300:
        generation = ITDB_IPOD_GENERATION_SHUFFLE_1;
        break;
    case 0x1301:
        generation = ITDB_IPOD_GENERATION_SHUFFLE_2;
        break;
    case 0x1302:
        generation = ITDB_IPOD_GENERATION_SHUFFLE_3;
        break;
    case 0x1303:
        generation = ITDB_IPOD_GENERATION_SHUFFLE_4;
        break;
    default:
        return {};
    }
    const QByteArray path = QFile::encodeName(mountpoint);
    Itdb_Device *device = itdb_device_new();
    itdb_device_set_mountpoint(device, path.constData());
    const bool known = itdb_device_get_ipod_info(device)->ipod_generation != ITDB_IPOD_GENERATION_UNKNOWN;
    itdb_device_free(device);
    if (known)
        return {};

    double gigabytes = 0;
    struct statvfs st;
    if (statvfs(path.constData(), &st) == 0)
        gigabytes = static_cast<double>(st.f_blocks) * static_cast<double>(st.f_frsize) / 1e9;
    const Itdb_IpodInfo *best = nullptr;
    for (const Itdb_IpodInfo *info = itdb_info_get_ipod_info_table(); info->model_number; ++info) {
        if (info->ipod_generation != generation)
            continue;
        if (!best || qAbs(info->capacity - gigabytes) < qAbs(best->capacity - gigabytes))
            best = info;
    }
    // libgpod reads a model number after its leading letter: "MA546".
    return best ? QByteArray("M") + best->model_number : QByteArray();
}

bool IpodDb::isEarlyShuffle() const
{
    const Itdb_IpodGeneration generation = generationOf(m_db);
    return generation == ITDB_IPOD_GENERATION_SHUFFLE_1 || generation == ITDB_IPOD_GENERATION_SHUFFLE_2;
}

void IpodDb::close()
{
    if (m_db)
        itdb_free(m_db);
    m_db = nullptr;
    m_byId.clear();
    m_mountpoint.clear();
    m_identified = false;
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
    switch (generationOf(m_db)) {
    case ITDB_IPOD_GENERATION_SHUFFLE_1:
    case ITDB_IPOD_GENERATION_SHUFFLE_2:
        info.playlists = false;
        info.lossless = false;
        info.shuffle = true;
        break;
    case ITDB_IPOD_GENERATION_SHUFFLE_3:
    case ITDB_IPOD_GENERATION_SHUFFLE_4:
        info.shuffle = true;
        break;
    default:
        break;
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

Track IpodDb::track(quint64 dbid) const
{
    Itdb_Track *track = m_byId.value(dbid);
    return track ? describe(track) : Track();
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
    const bool earlyShuffle = isEarlyShuffle();
    if (earlyShuffle)
        orderForShuffle();
    // Where libgpod puts the SysInfo that says what a shuffle is.
    if (m_identified)
        QDir(m_mountpoint).mkpath(QStringLiteral("iPod_Control/Device"));
    GError *gerror = nullptr;
    if (!itdb_write(m_db, &gerror)) {
        *error = takeError(&gerror, QStringLiteral("Couldn't write the iPod's database"));
        return false;
    }
    // A SysInfo that couldn't be written is noted but doesn't stop the write.
    if (gerror)
        qWarning("omapod: %s", qPrintable(takeError(&gerror, {})));
    m_identified = false;
    const bool ok = !earlyShuffle || fixShuffleDb(error);
    // The iPod is often unplugged right after; make sure it's on its disk.
    sync();
    return ok;
}

// The first two shuffles play their songs in the order the database lists
// them, when they aren't shuffling: albums together, in track order, as
// iTunes left them.
void IpodDb::orderForShuffle()
{
    Itdb_Playlist *mpl = itdb_playlist_mpl(m_db);
    if (!mpl)
        return;
    QHash<Itdb_Track *, QString> keys;
    for (GList *l = mpl->members; l; l = l->next) {
        auto *track = static_cast<Itdb_Track *>(l->data);
        keys.insert(track, Order::songKey(describe(track)));
    }
    mpl->members = g_list_sort_with_data(
        mpl->members,
        [](gconstpointer a, gconstpointer b, gpointer data) -> gint {
            const auto &keys = *static_cast<QHash<Itdb_Track *, QString> *>(data);
            const QString &ka = keys.value(static_cast<Itdb_Track *>(const_cast<gpointer>(a)));
            const QString &kb = keys.value(static_cast<Itdb_Track *>(const_cast<gpointer>(b)));
            return ka < kb ? -1 : kb < ka ? 1 : 0;
        },
        &keys);
}

// libgpod writes a first- or second-generation shuffle's iTunesSD with its
// "play when shuffling" flag the wrong way round, so the shuffle would skip
// every song in shuffle mode. It's set right here, and the volume is left
// alone, as iTunes leaves it: libgpod's own value isn't what iTunes writes.
bool IpodDb::fixShuffleDb(QString *error)
{
    gchar *found = itdb_get_itunessd_path(QFile::encodeName(m_mountpoint).constData());
    const QString path = found ? QFile::decodeName(found) : QString();
    g_free(found);
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadWrite)) {
        *error = QStringLiteral("Couldn't open the shuffle's song list");
        return false;
    }
    const qint64 count = g_list_length(m_db->tracks);
    const QByteArray header = file.read(3);
    const qint64 listed = header.size() == 3 ? (uchar(header[0]) << 16) | (uchar(header[1]) << 8) | uchar(header[2]) : -1;
    if (listed != count || file.size() != ShuffleHeader + count * ShuffleEntry) {
        qWarning("omapod: the shuffle's iTunesSD isn't laid out as expected; leaving it as libgpod wrote it");
        return true;
    }
    qint64 entry = ShuffleHeader;
    for (GList *l = m_db->tracks; l; l = l->next, entry += ShuffleEntry) {
        const auto *track = static_cast<Itdb_Track *>(l->data);
        if (track->volume == 0 && !(file.seek(entry + ShuffleVolume) && file.write(QByteArray(3, '\0')) == 3))
            break;
        const char play = track->skip_when_shuffling ? 0 : 1;
        if (!file.seek(entry + ShufflePlayFlag) || file.write(&play, 1) != 1)
            break;
    }
    if (entry != ShuffleHeader + count * ShuffleEntry || !file.flush()) {
        *error = QStringLiteral("Couldn't write the shuffle's song list");
        return false;
    }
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
