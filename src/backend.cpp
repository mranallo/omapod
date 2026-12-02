#include "backend.h"

#include "artprovider.h"
#include "filepicker.h"
#include "media.h"
#include "session.h"

#include <QCollator>
#include <QFileInfo>
#include <QLocale>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>

namespace {
// How much of a file's size it'll take on the iPod: lossless files become
// 256 kbps AAC, about a quarter of their size.
double estimateOnIpod(const QString &path)
{
    static const QStringList lossless = {"flac", "wav", "aif", "aiff", "aifc", "ape", "wv", "tta", "dsf", "dff"};
    const QFileInfo info(path);
    const QString ext = info.suffix().toLower();
    return static_cast<double>(info.size()) * (lossless.contains(ext) ? 0.25 : 1.0);
}

QString folded(const QString &text)
{
    return text.trimmed().toCaseFolded();
}

// "The Beatles" files under B, as on the iPod.
QString artistSortKey(const QString &artist)
{
    QString key = folded(artist);
    if (key.startsWith(QLatin1String("the ")))
        key = key.mid(4);
    return key;
}

QString albumKeyOf(const Track &track)
{
    return folded(track.albumOwner()) + QChar(0x1f) + folded(track.album);
}

QString songSortKey(const Track &t)
{
    const QString artist = artistSortKey(t.sortArtist.isEmpty() ? t.albumOwner() : t.sortArtist);
    const QString album = folded(t.sortAlbum.isEmpty() ? t.album : t.sortAlbum);
    return artist + QChar(0x1f) + album + QChar(0x1f) + QStringLiteral("%1%2").arg(t.discNumber, 3, 10, QChar('0')).arg(t.trackNumber, 4, 10, QChar('0'))
           + folded(t.sortTitle.isEmpty() ? t.title : t.sortTitle);
}
}

Backend::Backend(FilePicker *picker, ArtProvider *art, QObject *parent)
    : QObject(parent), m_picker(picker), m_art(art), m_songs(&m_tracks), m_playlistModel(&m_playlists, &m_tracks)
{
    m_dataDirectory = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/omapod";
    m_cacheDirectory = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/omapod";
    Media::toolsPresent(&m_missingTool);

    m_refresh.setSingleShot(true);
    m_refresh.setInterval(40);
    connect(&m_refresh, &QTimer::timeout, this, &Backend::refreshNow);
    m_push.setSingleShot(true);
    m_push.setInterval(250);
    connect(&m_push, &QTimer::timeout, this, &Backend::pushPlaylists);
    m_arrivedTimer.setSingleShot(true);
    m_arrivedTimer.setInterval(120);
    connect(&m_arrivedTimer, &QTimer::timeout, this, [this] {
        emit arrived(m_arrived);
        m_arrived.clear();
    });

    if (m_picker) {
        connect(m_picker, &FilePicker::picked, this, [this](const QList<QUrl> &urls) { addUrls(urls); });
        connect(m_picker, &FilePicker::failed, this, &Backend::toast);
    }

    connect(&m_devices, &DeviceWatcher::changed, this, &Backend::devicesChanged);
    connect(&m_devices, &DeviceWatcher::mountingChanged, this, [this](const QString &label) {
        m_mounting = label;
        emit stateChanged();
    });
    connect(&m_devices, &DeviceWatcher::problem, this, [this](const QString &message) {
        if (m_state == "waiting" || m_state == "ejected")
            setState("waiting", message);
        else
            emit toast(message);
    });
    connect(&m_devices, &DeviceWatcher::ejected, this, [this](const QString &, const QString &error) {
        if (!error.isEmpty()) {
            emit toast(tr("Couldn't eject the iPod: %1").arg(error));
            m_mount = {};
            setState("waiting");
            devicesChanged();
            return;
        }
        setState("ejected");
        devicesChanged();
    });

    const QString extra = qEnvironmentVariable("OMAPOD_EXTRA_MOUNTS");
    m_devices.setExtraMounts(extra.split(':', Qt::SkipEmptyParts), qEnvironmentVariable("OMAPOD_ONLY_EXTRA") == "1");
    QTimer::singleShot(0, &m_devices, &DeviceWatcher::rescan);
}

Backend::~Backend()
{
    finish();
}

void Backend::setFolders(const QString &dataDirectory, const QString &cacheDirectory)
{
    m_dataDirectory = dataDirectory;
    m_cacheDirectory = cacheDirectory;
}

void Backend::setState(const QString &state, const QString &problem)
{
    if (state == m_state && problem == m_problem)
        return;
    m_state = state;
    m_problem = problem;
    if (state != "ejected")
        m_ejectedName.clear();
    emit stateChanged();
}

// ---- devices and the session

QVariantList Backend::ipods() const
{
    QVariantList out;
    for (const IpodMount &ipod : m_devices.ipods())
        out.append(QVariantMap{{"mount", ipod.mountpoint}, {"label", ipod.label}});
    return out;
}

QString Backend::ipodModel() const
{
    if (m_device.generation.isEmpty())
        return m_device.capacityGb > 0 ? tr("iPod · %1 GB").arg(m_device.capacityGb) : QStringLiteral("iPod");
    // libgpod says "Classic (2nd Gen.)"; the iPod's own name reads better.
    QString generation = m_device.generation;
    generation.remove(QRegularExpression(R"(\s*\(.*\)\s*)"));
    return m_device.capacityGb > 0 ? tr("iPod %1 · %2 GB").arg(generation).arg(m_device.capacityGb)
                                   : tr("iPod %1").arg(generation);
}

void Backend::devicesChanged()
{
    emit ipodsChanged();
    const QVector<IpodMount> ipods = m_devices.ipods();
    if (m_state == "ejecting")
        return;
    if (!m_mount.mountpoint.isEmpty()) {
        const bool present = std::any_of(ipods.begin(), ipods.end(),
                                         [this](const IpodMount &i) { return i.mountpoint == m_mount.mountpoint; });
        if (present)
            return;
        const bool lost = unsaved() || adding();
        closeSession(false, false);
        m_mount = {};
        emit deviceChanged();
        if (lost)
            emit toast(tr("The iPod was unplugged before its changes were saved."));
        setState("waiting");
    }
    if (ipods.isEmpty()) {
        if (m_state != "ejected" && m_state != "waiting")
            setState("waiting");
        return;
    }
    IpodMount pick = ipods.first();
    for (const IpodMount &ipod : ipods)
        if (ipod.mountpoint == m_chosenMount)
            pick = ipod;
    openSession(pick);
}

void Backend::openSession(const IpodMount &mount)
{
    closeSession(false, false);
    m_mount = mount;
    m_device = {};
    m_device.name = mount.label;
    m_total = m_free = 0;
    m_tracks.clear();
    m_searchText.clear();
    m_playlists.clear();
    m_undo.clear();
    m_redo.clear();
    m_generation = m_savedGeneration = 0;
    m_tracksUnsaved = false;
    m_saveError.clear();
    m_view = "songs";
    m_viewId.clear();
    refreshNow();
    setState("opening");
    emit deviceChanged();
    emit undoChanged();
    emit saveStateChanged();
    emit viewChanged();

    m_thread = new QThread(this);
    m_thread->setObjectName("omapod-session");
    auto *session = new Session(mount.mountpoint, mount.id, m_dataDirectory, m_cacheDirectory);
    session->moveToThread(m_thread);
    m_session = session;

    connect(session, &Session::opened, this,
            [this](const DeviceInfo &device, const QVector<Track> &tracks, const QVector<Playlist> &playlists) {
                m_device = device;
                if (m_device.name.isEmpty())
                    m_device.name = m_mount.label;
                for (const Track &track : tracks) {
                    m_tracks.insert(track.dbid, track);
                    indexTrack(track);
                }
                m_playlists = playlists;
                m_art->setSession(m_session);
                refreshNow();
                setState("ready");
                emit deviceChanged();
            });
    connect(session, &Session::openFailed, this, [this](const QString &message) {
        setState("failed", tr("Couldn't read this iPod's music: %1").arg(message));
    });
    connect(session, &Session::progress, this, [this](int done, int total, const QString &current) {
        m_addDone = done;
        m_addTotal = total;
        if (!current.isEmpty())
            m_addCurrent = current;
        emit progressChanged();
    });
    connect(session, &Session::added, this, [this](int job, const QString &source, const Track &track) {
        m_tracks.insert(track.dbid, track);
        indexTrack(track);
        const quint64 playlist = m_jobPlaylist.value(job);
        if (playlist) {
            // Not an undo step of its own: added to every saved state too, so
            // undoing something else doesn't take the new song back out.
            auto append = [&](QVector<Playlist> &lists) {
                for (Playlist &p : lists)
                    if (p.id == playlist)
                        p.tracks.append(track.dbid);
            };
            append(m_playlists);
            for (UndoStep &step : m_undo)
                append(step.playlists);
            for (UndoStep &step : m_redo)
                append(step.playlists);
            ++m_generation;
            m_push.start();
        }
        m_tracksUnsaved = true;
        m_arrived.append(QString::number(track.dbid));
        m_arrivedTimer.start();
        addFinished(job, source);
        scheduleRefresh();
        emit saveStateChanged();
    });
    connect(session, &Session::skipped, this, [this](int job, const QString &source, quint64 existing) {
        const quint64 playlist = m_jobPlaylist.value(job);
        if (Playlist *p = playlist ? findPlaylist(playlist) : nullptr) {
            // Already on the iPod: the one there goes in the playlist.
            if (!p->tracks.contains(existing)) {
                p->tracks.append(existing);
                ++m_generation;
                m_push.start();
                scheduleRefresh();
            }
        }
        addFinished(job, source);
    });
    connect(session, &Session::addFailed, this, [this](int job, const QString &source, const QString &reason) {
        qWarning("omapod: %s: %s", qPrintable(source), qPrintable(reason));
        addFinished(job, source);
    });
    connect(session, &Session::addsFinished, this,
            [this](int added, int skipped, int failed, const QString &stopReason) {
                m_addDone = m_addTotal = 0;
                m_addCurrent.clear();
                m_pendingBytes = 0;
                m_estimates.clear();
                m_jobPlaylist.clear();
                emit progressChanged();
                QStringList parts;
                if (added)
                    parts << tr("Added %n songs", "", added);
                if (skipped)
                    parts << tr("%n already there", "", skipped);
                if (failed)
                    parts << tr("%n couldn't be added", "", failed);
                if (!stopReason.isEmpty())
                    parts.prepend(stopReason);
                if (!parts.isEmpty())
                    emit toast(parts.join(QStringLiteral(" · ")));
            });
    connect(session, &Session::savingChanged, this, [this](bool saving) {
        m_saving = saving;
        emit saveStateChanged();
    });
    connect(session, &Session::saved, this, [this](int generation) {
        m_savedGeneration = generation;
        m_tracksUnsaved = false;
        m_saveError.clear();
        emit saveStateChanged();
    });
    connect(session, &Session::saveFailed, this, [this](const QString &message) {
        const bool fresh = message != m_saveError;
        m_saveError = message;
        emit saveStateChanged();
        if (fresh)
            emit toast(message);
    });
    connect(session, &Session::spaceChanged, this, [this](qint64 total, qint64 free) {
        m_total = total;
        m_free = free;
        emit spaceChanged();
    });

    m_thread->start();
    QMetaObject::invokeMethod(session, &Session::open, Qt::QueuedConnection);
}

void Backend::closeSession(bool wait, bool reportFailure)
{
    if (!m_session)
        return;
    m_art->setSession(nullptr);
    Session *session = m_session;
    QThread *thread = m_thread;
    m_session = nullptr;
    m_thread = nullptr;
    session->disconnect(this);
    session->requestCancel();
    if (reportFailure)
        connect(session, &Session::saveFailed, this, &Backend::toast);
    if (wait) {
        QMetaObject::invokeMethod(session, &Session::close, Qt::BlockingQueuedConnection);
        thread->quit();
        thread->wait();
        delete session;
        delete thread;
    } else {
        connect(session, &Session::closed, thread, &QThread::quit);
        connect(thread, &QThread::finished, session, &QObject::deleteLater);
        connect(thread, &QThread::finished, thread, &QObject::deleteLater);
        QMetaObject::invokeMethod(session, &Session::close, Qt::QueuedConnection);
    }
    m_addDone = m_addTotal = 0;
    m_pendingBytes = 0;
    m_estimates.clear();
    m_jobPlaylist.clear();
    m_saving = false;
    emit progressChanged();
    emit saveStateChanged();
}

void Backend::selectIpod(const QString &mountpoint)
{
    m_chosenMount = mountpoint;
    if (mountpoint == m_mount.mountpoint)
        return;
    for (const IpodMount &ipod : m_devices.ipods()) {
        if (ipod.mountpoint == mountpoint) {
            m_push.stop();
            if (m_session)
                pushPlaylists();
            openSession(ipod);
            return;
        }
    }
}

void Backend::eject()
{
    if (!m_session || m_state != "ready")
        return;
    const IpodMount mount = m_mount;
    m_ejectedName = ipodName();
    m_push.stop();
    pushPlaylists();
    setState("ejecting");
    // The window stays responsive while the last changes are written; the
    // disk is unmounted once the session has closed.
    QThread *thread = m_thread;
    closeSession(false, true);
    connect(thread, &QThread::finished, this, [this, mount] {
        m_mount = {};
        m_device = {};
        m_tracks.clear();
        m_searchText.clear();
        m_playlists.clear();
        refreshNow();
        emit deviceChanged();
        m_devices.eject(mount);
    });
    m_ejectedName = ipodName();
}

void Backend::finish()
{
    if (!m_session)
        return;
    m_push.stop();
    pushPlaylists();
    closeSession(true, false);
}

void Backend::renameIpod(const QString &name)
{
    const QString trimmed = name.trimmed();
    if (!m_session || trimmed.isEmpty() || trimmed == m_device.name)
        return;
    m_device.name = trimmed;
    m_tracksUnsaved = true;
    QMetaObject::invokeMethod(m_session, [session = m_session, trimmed] { session->rename(trimmed); }, Qt::QueuedConnection);
    emit deviceChanged();
    emit saveStateChanged();
}

// ---- adding

void Backend::addMusic()
{
    if (m_state == "ready" && m_picker)
        m_picker->openMusic();
}

void Backend::addFolder()
{
    if (m_state == "ready" && m_picker)
        m_picker->openFolder();
}

void Backend::addUrls(const QList<QUrl> &urls, const QString &playlistId)
{
    QStringList paths;
    for (const QUrl &url : urls)
        if (url.isLocalFile())
            paths.append(url.toLocalFile());
    addPaths(paths, playlistId);
}

void Backend::addPaths(const QStringList &paths, const QString &playlistId)
{
    if (!m_session || m_state != "ready") {
        emit toast(tr("Plug in an iPod first"));
        return;
    }
    if (!m_mount.writable) {
        emit toast(tr("This iPod is mounted read-only, so nothing can be added."));
        return;
    }
    if (!m_missingTool.isEmpty()) {
        emit toast(tr("%1 isn't installed, so music can't be added.").arg(m_missingTool));
        return;
    }
    const QStringList files = Media::musicFiles(paths);
    if (files.isEmpty()) {
        emit toast(tr("There's no music there"));
        return;
    }
    const int job = ++m_nextJob;
    if (!playlistId.isEmpty())
        m_jobPlaylist.insert(job, playlistId.toULongLong());
    for (const QString &file : files) {
        const double estimate = estimateOnIpod(file);
        m_estimates[file] += estimate;
        m_pendingBytes += estimate;
    }
    m_addTotal += files.size();
    emit progressChanged();
    QMetaObject::invokeMethod(m_session, [session = m_session, job, files] { session->add(job, files); },
                              Qt::QueuedConnection);
}

void Backend::addFinished(int, const QString &source)
{
    const auto it = m_estimates.find(source);
    if (it != m_estimates.end()) {
        m_pendingBytes = qMax(0.0, m_pendingBytes - it.value());
        m_estimates.erase(it);
        emit progressChanged();
    }
}

void Backend::cancelAdding()
{
    if (!m_session)
        return;
    m_session->requestCancel();
    QMetaObject::invokeMethod(m_session, &Session::cancelAdds, Qt::QueuedConnection);
}

// ---- removing

void Backend::removeFromIpod(const QStringList &ids)
{
    if (!m_session || ids.isEmpty())
        return;
    QList<quint64> dbids;
    for (const QString &id : ids) {
        const quint64 dbid = id.toULongLong();
        if (m_tracks.remove(dbid)) {
            m_searchText.remove(dbid);
            dbids.append(dbid);
        }
    }
    if (dbids.isEmpty())
        return;
    const QSet<quint64> gone(dbids.begin(), dbids.end());
    auto strip = [&gone](QVector<Playlist> &lists) {
        for (Playlist &p : lists)
            p.tracks.removeIf([&gone](quint64 dbid) { return gone.contains(dbid); });
    };
    strip(m_playlists);
    for (UndoStep &step : m_undo)
        strip(step.playlists);
    for (UndoStep &step : m_redo)
        strip(step.playlists);
    ++m_generation;
    m_tracksUnsaved = true;
    QMetaObject::invokeMethod(m_session, [session = m_session, dbids] { session->remove(dbids); }, Qt::QueuedConnection);
    m_push.start();
    emit toast(tr("Removed %n songs from the iPod", "", dbids.size()));
    if (m_view == "album" && !std::any_of(m_tracks.begin(), m_tracks.end(),
                                          [this](const Track &t) { return albumKeyOf(t) == m_viewId; }))
        showView("albums");
    scheduleRefresh();
    emit saveStateChanged();
}

// ---- playlists

Playlist *Backend::findPlaylist(quint64 id)
{
    for (Playlist &playlist : m_playlists)
        if (playlist.id == id)
            return &playlist;
    return nullptr;
}

QString Backend::playlistName(const QString &id) const
{
    for (const Playlist &playlist : m_playlists)
        if (playlist.id == id.toULongLong())
            return playlist.name;
    return {};
}

QString Backend::nextPlaylistName() const
{
    QSet<QString> names;
    for (const Playlist &playlist : m_playlists)
        names.insert(playlist.name);
    const QString base = tr("New Playlist");
    if (!names.contains(base))
        return base;
    for (int n = 2;; ++n) {
        const QString name = QStringLiteral("%1 %2").arg(base).arg(n);
        if (!names.contains(name))
            return name;
    }
}

void Backend::editPlaylists(const std::function<void(QVector<Playlist> &)> &change)
{
    const QVector<Playlist> before = m_playlists;
    change(m_playlists);
    if (m_playlists == before)
        return;
    m_undo.append({before});
    if (m_undo.size() > 200)
        m_undo.removeFirst();
    m_redo.clear();
    playlistsEdited();
}

void Backend::playlistsEdited()
{
    ++m_generation;
    m_push.start();
    if (m_view == "playlist" && !findPlaylist(m_viewId.toULongLong()))
        showView("songs");
    // At once, so the list changes in the same frame as the edit.
    refreshNow();
    emit undoChanged();
    emit saveStateChanged();
}

void Backend::pushPlaylists()
{
    if (!m_session)
        return;
    QMetaObject::invokeMethod(
        m_session,
        [session = m_session, playlists = m_playlists, generation = m_generation] {
            session->setPlaylists(playlists, generation);
        },
        Qt::QueuedConnection);
}

QString Backend::createPlaylist(const QString &name, const QStringList &ids)
{
    if (!m_session)
        return {};
    quint64 id = 0;
    while (!id || findPlaylist(id))
        id = QRandomGenerator::global()->generate64() >> 1;
    Playlist playlist;
    playlist.id = id;
    playlist.name = name.trimmed().isEmpty() ? nextPlaylistName() : name.trimmed();
    for (const QString &song : ids) {
        const quint64 dbid = song.toULongLong();
        if (m_tracks.contains(dbid))
            playlist.tracks.append(dbid);
    }
    editPlaylists([&playlist](QVector<Playlist> &lists) { lists.append(playlist); });
    return QString::number(id);
}

void Backend::renamePlaylist(const QString &id, const QString &name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return;
    editPlaylists([&](QVector<Playlist> &lists) {
        for (Playlist &p : lists)
            if (p.id == id.toULongLong())
                p.name = trimmed;
    });
}

void Backend::deletePlaylist(const QString &id)
{
    const QString name = playlistName(id);
    editPlaylists([&](QVector<Playlist> &lists) {
        lists.removeIf([&](const Playlist &p) { return p.id == id.toULongLong(); });
    });
    if (!name.isEmpty())
        emit toast(tr("Deleted “%1” · Ctrl+Z brings it back").arg(name));
}

void Backend::addToPlaylist(const QString &id, const QStringList &ids)
{
    int added = 0;
    QString name;
    editPlaylists([&](QVector<Playlist> &lists) {
        for (Playlist &p : lists) {
            if (p.id != id.toULongLong())
                continue;
            name = p.name;
            for (const QString &song : ids) {
                const quint64 dbid = song.toULongLong();
                if (m_tracks.contains(dbid) && !p.tracks.contains(dbid)) {
                    p.tracks.append(dbid);
                    ++added;
                }
            }
        }
    });
    if (!name.isEmpty())
        emit toast(added ? tr("Added %n songs to “%1”", "", added).arg(name) : tr("Already in “%1”").arg(name));
}

namespace {
// Where each picked row of the song list is in the playlist itself: a row is
// a song and which time it appears, and a search hides every appearance of a
// song or none, so that still finds the right one.
QVector<int> playlistIndexes(const Playlist &playlist, const QVector<SongRowKey> &keys, const QVariantList &rows)
{
    QVector<int> out;
    for (const QVariant &row : rows) {
        const int r = row.toInt();
        if (r < 0 || r >= keys.size())
            continue;
        const auto [dbid, nth] = keys[r];
        for (int i = 0, seen = 0; i < playlist.tracks.size(); ++i) {
            if (playlist.tracks[i] == dbid && seen++ == nth) {
                out.append(i);
                break;
            }
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}
}

void Backend::removeFromPlaylist(const QString &id, const QVariantList &rows)
{
    const QVector<SongRowKey> keys = m_songs.keys();
    editPlaylists([&](QVector<Playlist> &lists) {
        for (Playlist &p : lists) {
            if (p.id != id.toULongLong())
                continue;
            const QVector<int> indexes = playlistIndexes(p, keys, rows);
            for (int i = indexes.size() - 1; i >= 0; --i)
                p.tracks.remove(indexes[i]);
        }
    });
}

void Backend::moveInPlaylist(const QString &id, const QVariantList &rows, int to)
{
    const Playlist *target = findPlaylist(id.toULongLong());
    if (!target)
        return;
    const QVector<SongRowKey> keys = m_songs.keys();
    // The row the songs go in front of, as a playlist position.
    int before = -1;
    if (to >= 0 && to < keys.size()) {
        const QVector<int> at = playlistIndexes(*target, keys, {to});
        before = at.isEmpty() ? -1 : at.first();
    }
    editPlaylists([&](QVector<Playlist> &lists) {
        for (Playlist &p : lists) {
            if (p.id != id.toULongLong())
                continue;
            const QVector<int> indexes = playlistIndexes(p, keys, rows);
            if (indexes.isEmpty())
                return;
            QVector<quint64> moving, rest;
            int insertAt = -1;
            for (int i = 0; i < p.tracks.size(); ++i) {
                if (i == before)
                    insertAt = rest.size();
                if (indexes.contains(i))
                    moving.append(p.tracks[i]);
                else
                    rest.append(p.tracks[i]);
            }
            if (insertAt < 0)
                insertAt = rest.size();
            for (int i = 0; i < moving.size(); ++i)
                rest.insert(insertAt + i, moving[i]);
            p.tracks = rest;
        }
    });
    // The moved songs stay picked, where they landed.
    QVariantList landed;
    refreshNow();
    const QVector<SongRowKey> now = m_songs.keys();
    QSet<SongRowKey> moved;
    for (const QVariant &row : rows)
        if (row.toInt() >= 0 && row.toInt() < keys.size())
            moved.insert(keys[row.toInt()]);
    for (int r = 0; r < now.size(); ++r)
        if (moved.contains(now[r]))
            landed.append(r);
    m_songs.selectRows(landed);
}

void Backend::movePlaylist(int from, int to)
{
    editPlaylists([&](QVector<Playlist> &lists) {
        if (from < 0 || from >= lists.size() || to < 0 || to >= lists.size() || from == to)
            return;
        lists.move(from, to);
    });
}

void Backend::undo()
{
    if (m_undo.isEmpty())
        return;
    m_redo.append({m_playlists});
    m_playlists = m_undo.takeLast().playlists;
    playlistsEdited();
}

void Backend::redo()
{
    if (m_redo.isEmpty())
        return;
    m_undo.append({m_playlists});
    m_playlists = m_redo.takeLast().playlists;
    playlistsEdited();
}

// ---- views

void Backend::showView(const QString &view, const QString &id)
{
    if (view == m_view && id == m_viewId)
        return;
    m_view = view;
    m_viewId = id;
    m_songs.clearSelection();
    refreshNow();
    emit viewChanged();
}

void Backend::setQuery(const QString &query)
{
    if (query == m_query)
        return;
    m_query = query;
    emit queryChanged();
    scheduleRefresh();
}

QString Backend::viewTitle() const
{
    if (m_view == "playlist")
        return playlistName(m_viewId);
    if (m_view == "album")
        return m_albums.album(m_viewId).title;
    return {};
}

QString Backend::viewArtist() const
{
    return m_view == "album" ? m_albums.album(m_viewId).artist : QString();
}

QString Backend::viewArt() const
{
    if (m_view != "album")
        return {};
    const quint64 art = m_albums.album(m_viewId).art;
    return art ? QString::number(art) : QString();
}

int Backend::viewYear() const
{
    return m_view == "album" ? m_albums.album(m_viewId).year : 0;
}

void Backend::indexTrack(const Track &t)
{
    m_searchText.insert(t.dbid, folded(QStringList{t.title, t.artist, t.album, t.albumArtist, t.genre, t.composer}
                                           .join(QChar(0x1f))));
}

bool Backend::matches(const Track &track) const
{
    if (m_query.trimmed().isEmpty())
        return true;
    const QString text = m_searchText.value(track.dbid);
    static const QRegularExpression space(R"(\s+)");
    for (const QString &word : folded(m_query).split(space, Qt::SkipEmptyParts))
        if (!text.contains(word))
            return false;
    return true;
}

void Backend::scheduleRefresh()
{
    if (!m_refresh.isActive())
        m_refresh.start();
}

QVector<quint64> Backend::viewRows() const
{
    QVector<quint64> rows;
    if (m_view == "playlist") {
        for (const Playlist &p : m_playlists) {
            if (p.id != m_viewId.toULongLong())
                continue;
            for (const quint64 dbid : p.tracks) {
                const auto it = m_tracks.constFind(dbid);
                if (it != m_tracks.constEnd() && matches(*it))
                    rows.append(dbid);
            }
        }
        return rows;
    }
    if (m_view == "albums")
        return rows;

    QVector<std::pair<QString, quint64>> keyed;
    for (const Track &t : m_tracks) {
        bool wanted = false;
        if (m_view == "songs")
            wanted = t.isMusic();
        else if (m_view == "audiobooks")
            wanted = t.isAudiobook();
        else if (m_view == "podcasts")
            wanted = t.isPodcast();
        else if (m_view == "videos")
            wanted = t.isVideo();
        else if (m_view == "album")
            wanted = t.isMusic() && albumKeyOf(t) == m_viewId;
        if (wanted && matches(t))
            keyed.append({songSortKey(t), t.dbid});
    }
    std::sort(keyed.begin(), keyed.end());
    rows.reserve(keyed.size());
    for (const auto &[key, dbid] : keyed)
        rows.append(dbid);
    return rows;
}

QStringList Backend::albumSongIds(const QString &key) const
{
    QVector<std::pair<QString, quint64>> keyed;
    for (const Track &t : m_tracks) {
        if (t.isMusic() && albumKeyOf(t) == key)
            keyed.append({songSortKey(t), t.dbid});
    }
    std::sort(keyed.begin(), keyed.end());
    QStringList ids;
    ids.reserve(keyed.size());
    for (const auto &[sortKey, dbid] : keyed)
        ids.append(QString::number(dbid));
    return ids;
}

QVector<Album> Backend::albumList() const
{
    QHash<QString, Album> albums;
    QHash<QString, QString> sortKeys;
    QHash<QString, std::pair<QString, quint64>> firstArt;
    QSet<QString> matching;
    for (const Track &t : m_tracks) {
        if (!t.isMusic())
            continue;
        const QString key = albumKeyOf(t);
        Album &album = albums[key];
        if (album.key.isEmpty()) {
            album.key = key;
            album.title = t.album;
            album.artist = t.albumOwner();
            sortKeys.insert(key, artistSortKey(t.sortAlbumArtist.isEmpty() ? t.albumOwner() : t.sortAlbumArtist));
        }
        album.year = qMax(album.year, t.year);
        album.count += 1;
        album.lengthMs += t.lengthMs;
        if (t.hasArtwork) {
            const QString order = songSortKey(t);
            auto it = firstArt.find(key);
            if (it == firstArt.end() || order < it->first)
                firstArt.insert(key, {order, t.dbid});
        }
        if (matches(t))
            matching.insert(key);
    }
    QVector<Album> out;
    for (auto it = albums.begin(); it != albums.end(); ++it) {
        if (!matching.contains(it.key()))
            continue;
        Album album = it.value();
        album.art = firstArt.value(it.key()).second;
        out.append(album);
    }
    std::sort(out.begin(), out.end(), [&sortKeys](const Album &a, const Album &b) {
        const QString ka = sortKeys.value(a.key), kb = sortKeys.value(b.key);
        if (ka != kb)
            return ka < kb;
        if (a.year != b.year)
            return a.year < b.year;
        return folded(a.title) < folded(b.title);
    });
    return out;
}

void Backend::refreshNow()
{
    m_refresh.stop();
    for (int i = 0; i < 4; ++i)
        m_counts[i] = m_bytes[i] = 0;
    // Counted whatever the search, so the sidebar says what's on the iPod.
    QSet<QString> albumKeys;
    for (const Track &t : m_tracks) {
        const int kind = t.isAudiobook() ? 1 : t.isPodcast() ? 2 : t.isVideo() ? 3 : 0;
        ++m_counts[kind];
        m_bytes[kind] += t.size;
        if (t.isMusic())
            albumKeys.insert(albumKeyOf(t));
    }
    m_albumCount = albumKeys.size();
    m_songs.setRows(viewRows());
    m_songs.refresh();
    m_albums.setAlbums(albumList());
    m_playlistModel.sync();
    emit libraryChanged();
    emit spaceChanged();
    emit viewChanged();
}

QVariantList Backend::usage() const
{
    QVariantList out;
    const char *kinds[] = {"music", "audiobooks", "podcasts", "videos"};
    qint64 known = 0;
    for (int i = 0; i < 4; ++i) {
        out.append(QVariantMap{{"kind", QLatin1String(kinds[i])},
                               {"bytes", static_cast<double>(m_bytes[i])},
                               {"count", m_counts[i]}});
        known += m_bytes[i];
    }
    const qint64 used = qMax<qint64>(0, m_total - m_free);
    out.append(QVariantMap{{"kind", QStringLiteral("other")},
                           {"bytes", static_cast<double>(qMax<qint64>(0, used - known))},
                           {"count", 0}});
    return out;
}

// ---- formatting

QString Backend::formatSize(double bytes) const
{
    return QLocale().formattedDataSize(static_cast<qint64>(bytes), bytes >= 1e9 ? 1 : 0,
                                       QLocale::DataSizeTraditionalFormat);
}

QString Backend::formatLength(double ms) const
{
    const qint64 seconds = static_cast<qint64>(ms / 1000);
    const QLocale locale;
    if (seconds >= 3600)
        return QStringLiteral("%1:%2:%3")
            .arg(locale.toString(seconds / 3600))
            .arg(seconds / 60 % 60, 2, 10, QChar('0'))
            .arg(seconds % 60, 2, 10, QChar('0'));
    return QStringLiteral("%1:%2").arg(locale.toString(seconds / 60)).arg(seconds % 60, 2, 10, QChar('0'));
}

QString Backend::formatTotal(double ms) const
{
    const qint64 minutes = static_cast<qint64>(ms / 60000);
    const QLocale locale;
    if (minutes >= 24 * 60)
        return tr("%1 d %2 h").arg(locale.toString(minutes / (24 * 60))).arg(locale.toString(minutes / 60 % 24));
    if (minutes >= 60)
        return tr("%1 h %2 min").arg(locale.toString(minutes / 60)).arg(locale.toString(minutes % 60));
    return tr("%1 min").arg(locale.toString(minutes));
}
