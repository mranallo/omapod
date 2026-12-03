#include "session.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QThread>
#include <QtConcurrent>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/statvfs.h>
#include <unistd.h>

namespace {
struct DiskSpace {
    qint64 total = 0;
    qint64 free = 0;
};

DiskSpace diskSpace(const QString &path)
{
    struct statvfs st;
    if (statvfs(QFile::encodeName(path).constData(), &st) != 0)
        return {};
    return {static_cast<qint64>(st.f_blocks) * static_cast<qint64>(st.f_frsize),
            static_cast<qint64>(st.f_bavail) * static_cast<qint64>(st.f_frsize)};
}

// The lock omapod-folio holds while it changes an iPod, so the two never
// write the same database at once.
class IpodLock {
public:
    explicit IpodLock(const QString &id)
    {
        QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
        if (runtime.isEmpty())
            runtime = QStringLiteral("/run/user/%1").arg(getuid());
        const QString folder = runtime + "/omapod-state/" + id;
        QDir().mkpath(folder);
        m_fd = ::open(QFile::encodeName(folder + "/lock").constData(), O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
    }
    ~IpodLock()
    {
        if (m_fd >= 0) {
            if (m_held)
                flock(m_fd, LOCK_UN);
            ::close(m_fd);
        }
    }
    // Waits a few seconds at most: another program can hold it for minutes.
    bool take()
    {
        if (m_fd < 0)
            return true;
        for (int i = 0; i < 50; ++i) {
            if (flock(m_fd, LOCK_EX | LOCK_NB) == 0)
                return m_held = true;
            QThread::msleep(100);
        }
        return false;
    }

private:
    int m_fd = -1;
    bool m_held = false;
};
}

Session::Session(const QString &mountpoint, const QString &id, const QString &dataDirectory,
                 const QString &cacheDirectory, int usbProduct, QObject *parent)
    : QObject(parent), m_mountpoint(mountpoint), m_id(id), m_dataDirectory(dataDirectory),
      m_workDirectory(cacheDirectory + "/convert/" + id), m_usbProduct(usbProduct)
{
    // Conversions are the slow part; a few at once keeps the iPod busy
    // without making the desktop crawl.
    m_pool.setMaxThreadCount(qBound(1, QThread::idealThreadCount() / 2, 4));
}

Session::~Session()
{
    m_cancel = true;
    m_pool.waitForDone();
}

void Session::open()
{
    QString error;
    if (!m_db.open(m_mountpoint, &error, m_usbProduct)) {
        emit openFailed(error);
        return;
    }
    m_open = true;
    m_signature = signature();
    m_lastWrite = QDateTime::currentDateTimeUtc();
    QDir(m_workDirectory).removeRecursively();
    QDir().mkpath(m_workDirectory);

    m_writeTimer = new QTimer(this);
    m_writeTimer->setSingleShot(true);
    m_writeTimer->setInterval(WriteDelayMs);
    connect(m_writeTimer, &QTimer::timeout, this, [this] { writeNow(); });

    const DeviceInfo device = m_db.device();
    const QVector<Track> tracks = m_db.tracks();
    {
        QMutexLocker lock(&m_knownMutex);
        m_known.clear();
        for (const Track &track : tracks)
            m_known[Media::sameSongKey(track.title, track.artist, track.album)].append({track.lengthMs, track.dbid});
    }
    m_artworkSupported = device.artwork;
    m_lossless = device.lossless;
    m_spare = spareFor(diskSpace(m_mountpoint).total);
    emit opened(device, tracks, m_db.playlists());
    reportSpace();
}

QByteArray Session::signature() const
{
    QByteArray out;
    for (const char *name : {"iTunesDB", "iTunesCDB"}) {
        const QFileInfo info(m_mountpoint + "/iPod_Control/iTunes/" + QLatin1String(name));
        if (info.exists())
            out += QByteArray::number(info.lastModified().toMSecsSinceEpoch()) + ':' + QByteArray::number(info.size()) + ';';
    }
    return out;
}

void Session::reportSpace()
{
    const DiskSpace space = diskSpace(m_mountpoint);
    emit spaceChanged(space.total, space.free);
}

quint64 Session::knownDuplicate(const Track &meta) const
{
    // Untagged files are told apart by nothing but their names: never taken
    // for one another.
    if (meta.artist.isEmpty() && meta.album.isEmpty())
        return 0;
    QMutexLocker lock(&m_knownMutex);
    const auto matches = m_known.value(Media::sameSongKey(meta.title, meta.artist, meta.album));
    for (const auto &[length, dbid] : matches) {
        if (qAbs(length - meta.lengthMs) < 2000)
            return dbid;
    }
    return 0;
}

void Session::remember(const Track &track)
{
    QMutexLocker lock(&m_knownMutex);
    m_known[Media::sameSongKey(track.title, track.artist, track.album)].append({track.lengthMs, track.dbid});
}

// ---- adding

void Session::add(int job, const QStringList &paths)
{
    if (!m_open)
        return;
    const QStringList files = Media::musicFiles(paths);
    for (const QString &file : files)
        m_queue.enqueue({job, file, nullptr});
    m_total += files.size();
    if (files.isEmpty()) {
        if (m_inflight.isEmpty() && m_queue.isEmpty())
            emit addsFinished(0, 0, 0, tr("There's no music there"));
        return;
    }
    emit progress(m_done, m_total, QString());
    fill();
}

void Session::addCopies(int job, const QVector<CopySource> &sources)
{
    if (!m_open)
        return;
    for (const CopySource &source : sources)
        m_queue.enqueue({job, source.file, std::make_shared<const CopySource>(source)});
    m_total += sources.size();
    if (sources.isEmpty()) {
        if (m_inflight.isEmpty() && m_queue.isEmpty())
            emit addsFinished(0, 0, 0, tr("There's nothing there to copy"));
        return;
    }
    emit progress(m_done, m_total, QString());
    fill();
}

QVector<CopySource> Session::copySources(const QList<quint64> &dbids)
{
    QVector<CopySource> out;
    if (!m_open)
        return out;
    for (const quint64 dbid : dbids) {
        const QString file = m_db.trackFile(dbid);
        if (file.isEmpty() || !m_db.hasTrack(dbid))
            continue;
        CopySource source{file, m_db.track(dbid), {}};
        if (source.meta.hasArtwork) {
            const QImage image = m_db.artwork(dbid);
            QBuffer png(&source.artwork);
            if (!image.isNull() && png.open(QIODevice::WriteOnly))
                image.save(&png, "PNG");
        }
        out.append(source);
    }
    return out;
}

Prepared Session::prepare(const Queued &queued, int serial) const
{
    const QString &path = queued.path;
    Prepared p;
    p.job = queued.job;
    p.source = path;
    if (m_cancel)
        return p;
    const Media::Probe probe = Media::probe(path);
    if (!probe.ok) {
        p.error = tr("Not a music file");
        return p;
    }
    p.meta = Media::describe(path, probe);
    if (queued.copy) {
        // What the other iPod knows about it outranks the file's own tags,
        // which an iPod's files don't always carry.
        const Track &known = queued.copy->meta;
        const Track fromFile = p.meta;
        p.meta = known;
        if (known.title.isEmpty())
            p.meta.title = fromFile.title;
        p.meta.dbid = 0;
        p.meta.plays = 0;
        p.meta.added = 0;
        p.meta.hasArtwork = false;
        p.meta.mediaType = known.isAudiobook() ? MediaType::Audiobook : MediaType::Audio;
        p.meta.lengthMs = fromFile.lengthMs > 0 ? fromFile.lengthMs : known.lengthMs;
        p.meta.bitrate = fromFile.bitrate;
        p.meta.sampleRate = fromFile.sampleRate;
    }
    if (const quint64 existing = knownDuplicate(p.meta)) {
        p.duplicateOf = existing;
        return p;
    }
    Media::Plan plan;
    QString error;
    if (!Media::plan(path, probe, &plan, &error, m_lossless)) {
        p.error = tr("Not a music file");
        return p;
    }
    p.meta.fileType = plan.fileType;
    p.file = path;
    if (plan.mode != Media::Mode::Copy) {
        const QString out = QDir(m_workDirectory).filePath(QStringLiteral("%1.m4a").arg(serial));
        if (!Media::convert(path, probe, plan.mode, out, &error, &m_cancel)) {
            if (!m_cancel)
                p.error = tr("Couldn't convert it: %1").arg(error);
            return p;
        }
        p.file = out;
        p.temporary = true;
        const Media::Probe converted = Media::probe(out);
        if (converted.ok) {
            p.meta.bitrate = converted.bitrate;
            p.meta.sampleRate = converted.sampleRate;
            if (converted.duration > 0)
                p.meta.lengthMs = static_cast<int>(converted.duration * 1000);
        }
    }
    if (m_artworkSupported) {
        p.artwork = Media::artwork(path, probe);
        if (p.artwork.isEmpty() && queued.copy)
            p.artwork = queued.copy->artwork;
    }
    return p;
}

void Session::fill()
{
    while (!m_queue.isEmpty() && m_inflight.size() < m_pool.maxThreadCount() + 1) {
        const Queued queued = m_queue.dequeue();
        const int serial = ++m_serial;
        auto watcher = std::make_shared<QFutureWatcher<Prepared>>();
        connect(watcher.get(), &QFutureWatcher<Prepared>::finished, this, &Session::commitReady);
        watcher->setFuture(QtConcurrent::run(&m_pool, [this, queued, serial] { return prepare(queued, serial); }));
        m_inflight.append({watcher});
    }
}

// Commits finished files in the order they were dropped, one per turn of the
// event loop, so playlist changes made meanwhile get their turn too.
void Session::commitReady()
{
    if (m_inflight.isEmpty() || !m_inflight.first().watcher->isFinished())
        return;
    const InFlight next = m_inflight.takeFirst();
    commit(next.watcher->result());
    fill();
    if (m_inflight.isEmpty() && m_queue.isEmpty()) {
        finishAdds(m_full ? tr("The iPod is full") : QString());
        return;
    }
    if (!m_inflight.isEmpty() && m_inflight.first().watcher->isFinished())
        QTimer::singleShot(0, this, &Session::commitReady);
}

void Session::commit(Prepared p)
{
    auto cleanup = [&p] {
        if (p.temporary)
            QFile::remove(p.file);
    };
    if (m_cancel) {
        cleanup();
        return;
    }
    ++m_done;
    if (!p.error.isEmpty() || p.meta.title.isEmpty()) {
        ++m_failed;
        emit addFailed(p.job, p.source, p.error.isEmpty() ? tr("Couldn't add it") : p.error);
        cleanup();
        return;
    }
    // Checked again here: two copies of one song can be prepared side by side.
    const quint64 duplicate = p.duplicateOf ? p.duplicateOf : knownDuplicate(p.meta);
    if (duplicate) {
        ++m_skipped;
        emit skipped(p.job, p.source, duplicate);
        cleanup();
        return;
    }
    const qint64 size = QFileInfo(p.file).size();
    if (m_full || diskSpace(m_mountpoint).free < size + m_spare) {
        m_full = true;
        ++m_failed;
        emit addFailed(p.job, p.source, tr("The iPod is full"));
        cleanup();
        // Nothing after it fits either; the rest are let go.
        m_failed += m_queue.size();
        m_queue.clear();
        return;
    }

    emit progress(m_done, m_total, p.meta.title);
    QString error, warning;
    const Track track = m_db.addTrack(p.meta, p.file, p.artwork, &error, &warning);
    cleanup();
    if (!track.dbid) {
        ++m_failed;
        emit addFailed(p.job, p.source, tr("Couldn't add it: %1").arg(error));
        return;
    }
    remember(track);
    ++m_added;
    ++m_unwritten;
    m_dirty = true;
    emit added(p.job, p.source, track);
    if (m_unwritten >= WriteEveryTracks || m_lastWrite.secsTo(QDateTime::currentDateTimeUtc()) >= WriteEverySeconds)
        writeNow();
}

void Session::finishAdds(const QString &stopReason)
{
    emit addsFinished(m_added, m_skipped, m_failed, stopReason);
    m_total = m_done = m_added = m_skipped = m_failed = 0;
    m_full = false;
    if (m_dirty)
        writeNow();
}

void Session::cancelAdds()
{
    m_cancel = true;
    m_queue.clear();
    for (const InFlight &flight : std::as_const(m_inflight)) {
        flight.watcher->disconnect(this);
        flight.watcher->waitForFinished();
        const Prepared p = flight.watcher->result();
        if (p.temporary)
            QFile::remove(p.file);
    }
    const bool wasAdding = !m_inflight.isEmpty() || m_total > 0;
    m_inflight.clear();
    m_cancel = false;
    if (wasAdding)
        finishAdds(tr("Stopped"));
}

// ---- other changes

void Session::remove(const QList<quint64> &dbids)
{
    if (!m_open)
        return;
    m_filesToDelete += m_db.removeTracks(dbids);
    {
        QMutexLocker lock(&m_knownMutex);
        const QSet<quint64> gone(dbids.begin(), dbids.end());
        for (auto it = m_known.begin(); it != m_known.end(); ++it)
            it->removeIf([&gone](const QPair<int, quint64> &entry) { return gone.contains(entry.second); });
    }
    emit removed(dbids);
    dirty();
}

void Session::setPlaylists(const QVector<Playlist> &playlists, int generation)
{
    m_playlists = playlists;
    m_playlistsChanged = true;
    m_generation = generation;
    dirty();
}

void Session::rename(const QString &name)
{
    if (!m_open || name.trimmed().isEmpty())
        return;
    m_db.rename(name);
    dirty();
}

void Session::dirty()
{
    m_dirty = true;
    if (m_writeTimer)
        m_writeTimer->start();
}

void Session::flush()
{
    writeNow();
}

void Session::close()
{
    if (m_open) {
        cancelAdds();
        writeNow();
        m_db.close();
        m_open = false;
        QDir(m_workDirectory).removeRecursively();
    }
    emit closed();
}

// ---- writing

void Session::backupOnce()
{
    if (m_backedUp)
        return;
    const QString root = m_dataDirectory + "/backups/" + m_id;
    const QString folder = root + "/" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
    QDir().mkpath(folder);
    for (const char *path : {"iTunes/iTunesDB", "iTunes/iTunesCDB", "iTunes/iTunesSD", "Artwork/ArtworkDB"}) {
        const QString source = m_mountpoint + "/iPod_Control/" + QLatin1String(path);
        if (QFileInfo(source).isFile())
            QFile::copy(source, folder + "/" + QFileInfo(source).fileName());
    }
    static const QRegularExpression stamp(R"(^\d{8}-\d{6}$)");
    QStringList sets = QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    sets.removeIf([](const QString &name) { return !stamp.match(name).hasMatch(); });
    while (sets.size() > BackupsKept)
        QDir(root + "/" + sets.takeFirst()).removeRecursively();
    m_backedUp = true;
}

bool Session::writeNow()
{
    if (m_writeTimer)
        m_writeTimer->stop();
    if (!m_open || !m_dirty)
        return true;
    if (m_writeBlocked.isEmpty() && signature() != m_signature)
        m_writeBlocked = tr("Another program changed the music on this iPod. Unplug it and plug it back in to "
                            "pick up its changes.");
    if (!m_writeBlocked.isEmpty()) {
        emit saveFailed(m_writeBlocked);
        return false;
    }

    emit savingChanged(true);
    backupOnce();
    if (m_playlistsChanged) {
        m_db.setPlaylists(m_playlists);
        m_playlistsChanged = false;
    }
    IpodLock lock(m_id);
    QString error;
    bool ok = false;
    if (!lock.take())
        error = tr("omaPOD in Folio is changing this iPod");
    else
        ok = m_db.write(&error);
    m_signature = signature();
    emit savingChanged(false);
    if (!ok) {
        emit saveFailed(tr("Couldn't save to the iPod: %1").arg(error));
        // Tried again a little later; nothing is lost from memory meanwhile.
        m_writeTimer->start(5000);
        return false;
    }
    // Files of removed songs go only now that nothing refers to them.
    for (const QString &file : std::as_const(m_filesToDelete))
        QFile::remove(file);
    m_filesToDelete.clear();
    m_dirty = false;
    m_unwritten = 0;
    m_lastWrite = QDateTime::currentDateTimeUtc();
    emit saved(m_generation);
    reportSpace();
    return true;
}

QImage Session::artwork(quint64 dbid)
{
    return m_open ? m_db.artwork(dbid) : QImage();
}
