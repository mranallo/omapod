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
// How much of a file's size it'll take on the iPod. Lossless files go on as
// they are or become Apple Lossless, about their own size (DSD, a fifth).
// Without Apple Lossless they become 320 kbps AAC, about a third of a FLAC.
double estimateOnIpod(const QString &path, bool appleLossless)
{
    static const QStringList compressed = {"flac", "ape", "wv", "tta"};
    static const QStringList uncompressed = {"wav", "aif", "aiff", "aifc"};
    static const QStringList dsd = {"dsf", "dff"};
    const QFileInfo info(path);
    const QString ext = info.suffix().toLower();
    double share = 1.0;
    if (dsd.contains(ext))
        share = appleLossless ? 0.2 : 0.06;
    else if (!appleLossless && compressed.contains(ext))
        share = 0.35;
    else if (!appleLossless && uncompressed.contains(ext))
        share = 0.23;
    return static_cast<double>(info.size()) * share;
}
}

QString Backend::Ipod::name() const
{
    if (!device.name.isEmpty())
        return device.name;
    return mount.label.isEmpty() ? QStringLiteral("iPod") : mount.label;
}

Backend::Backend(FilePicker *picker, ArtProvider *art, QObject *parent)
    : QObject(parent), m_picker(picker), m_art(art), m_songs(&m_noTracks), m_playlistModel(&m_noPlaylists, &m_noTracks)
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
        // Picked files go to the iPod that was shown when the picker opened.
        connect(m_picker, &FilePicker::picked, this, [this](const QList<QUrl> &urls) {
            if (!m_pickTarget.isEmpty() && find(m_pickTarget))
                addUrlsToIpod(m_pickTarget, urls);
            else
                addUrls(urls);
        });
        connect(m_picker, &FilePicker::failed, this, &Backend::toast);
    }

    connect(&m_devices, &DeviceWatcher::changed, this, &Backend::devicesChanged);
    connect(&m_devices, &DeviceWatcher::mountingChanged, this, [this](const QString &label) {
        m_mounting = label;
        emit stateChanged();
    });
    connect(&m_devices, &DeviceWatcher::problem, this, [this](const QString &message) {
        if (!m_current) {
            m_state = QStringLiteral("waiting");
            m_problem = message;
            m_ejectedName.clear();
            emit stateChanged();
        } else {
            emit toast(message);
        }
    });
    connect(&m_devices, &DeviceWatcher::ejected, this, &Backend::deviceEjected);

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

// ---- what the window shows

QString Backend::state() const
{
    return m_current ? m_current->state : m_state;
}

QString Backend::problem() const
{
    return m_current ? m_current->problem : m_problem;
}

QString Backend::ejectedName() const
{
    if (m_current && m_current->state == "ejecting")
        return m_current->name();
    return m_ejectedName;
}

QString Backend::ipodName() const
{
    return m_current ? m_current->name() : QStringLiteral("iPod");
}

QString Backend::ipodModel() const
{
    return m_current ? modelText(m_current->device) : QString();
}

QString Backend::modelText(const DeviceInfo &device)
{
    if (device.generation.isEmpty())
        return device.capacityGb > 0 ? tr("iPod · %1 GB").arg(device.capacityGb) : QStringLiteral("iPod");
    // libgpod says "Classic (2nd Gen.)"; the iPod's own name reads better.
    QString generation = device.generation;
    generation.remove(QRegularExpression(R"(\s*\(.*\)\s*)"));
    return device.capacityGb > 0 ? tr("iPod %1 · %2 GB").arg(generation).arg(device.capacityGb)
                                 : tr("iPod %1").arg(generation);
}

bool Backend::anyAdding() const
{
    return std::any_of(m_ipods.begin(), m_ipods.end(), [](const auto &ipod) { return ipod->adding(); });
}

int Backend::allAddDone() const
{
    int done = 0;
    for (const auto &ipod : m_ipods)
        done += ipod->addDone;
    return done;
}

int Backend::allAddTotal() const
{
    int total = 0;
    for (const auto &ipod : m_ipods)
        total += ipod->addTotal;
    return total;
}

// ---- the iPods

Backend::Ipod *Backend::find(const QString &mountpoint) const
{
    for (const auto &ipod : m_ipods)
        if (ipod->mount.mountpoint == mountpoint)
            return ipod.get();
    return nullptr;
}

Backend::Ipod *Backend::byNumber(int number) const
{
    for (const auto &ipod : m_ipods)
        if (ipod->number == number)
            return ipod.get();
    return nullptr;
}

// The iPod a session's signal is about, if that session is still its own: a
// closed session's last words are ignored.
Backend::Ipod *Backend::sessionIpod(int number, const Session *session) const
{
    Ipod *ipod = byNumber(number);
    return ipod && ipod->session == session ? ipod : nullptr;
}

void Backend::updateIpodList()
{
    QVector<IpodRow> rows;
    rows.reserve(int(m_ipods.size()));
    for (const auto &ipod : m_ipods) {
        IpodRow row;
        row.mount = ipod->mount.mountpoint;
        row.name = ipod->name();
        row.model = modelText(ipod->device);
        row.state = ipod->state;
        row.problem = ipod->problem;
        row.current = ipod.get() == m_current;
        row.writable = ipod->mount.writable;
        row.shuffle = ipod->device.shuffle;
        row.playlists = ipod->device.playlists;
        row.addDone = ipod->addDone;
        row.addTotal = ipod->addTotal;
        row.saving = ipod->saving;
        row.unsaved = ipod->unsaved();
        row.capacity = static_cast<double>(ipod->total);
        row.free = static_cast<double>(ipod->free);
        rows.append(row);
    }
    m_ipodModel.setIpods(rows);
}

void Backend::devicesChanged()
{
    const QVector<IpodMount> mounts = m_devices.ipods();
    auto mounted = [&mounts](const QString &mountpoint) {
        return std::any_of(mounts.begin(), mounts.end(),
                           [&mountpoint](const IpodMount &m) { return m.mountpoint == mountpoint; });
    };

    // Unplugged without being ejected. One being ejected goes when it's done.
    QVector<Ipod *> gone;
    for (const auto &ipod : m_ipods)
        if (ipod->state != "ejecting" && !mounted(ipod->mount.mountpoint))
            gone.append(ipod.get());
    for (Ipod *ipod : std::as_const(gone)) {
        if (ipod->unsaved() || ipod->adding())
            emit toast(tr("%1 was unplugged before its changes were saved.").arg(ipod->name()));
        closeSession(ipod, false, false);
        removeIpod(ipod);
    }

    // Plugged in: each opens at once. The first is shown; the others wait in
    // the list.
    for (const IpodMount &mount : mounts) {
        if (find(mount.mountpoint))
            continue;
        auto ipod = std::make_unique<Ipod>();
        ipod->mount = mount;
        ipod->number = ++m_nextNumber;
        Ipod *added = ipod.get();
        m_ipods.push_back(std::move(ipod));
        openSession(added);
        if (!m_current)
            setCurrent(added);
    }

    if (!m_current && m_state != "ejected" && m_state != "waiting") {
        m_state = QStringLiteral("waiting");
        emit stateChanged();
    }
    updateIpodList();
}

void Backend::removeIpod(Ipod *ipod)
{
    if (ipod == m_current) {
        Ipod *next = nextShown(ipod);
        // Nothing left to show: back to waiting, unless it just said goodbye.
        if (!next && m_state != "ejected") {
            m_state = QStringLiteral("waiting");
            m_problem.clear();
        }
        setCurrent(next);
    }
    m_ipods.erase(std::remove_if(m_ipods.begin(), m_ipods.end(), [ipod](const auto &i) { return i.get() == ipod; }),
                  m_ipods.end());
    updateIpodList();
}

// Which iPod the window turns to when `leaving` goes: one that's ready if
// there is one, else any that isn't going too.
Backend::Ipod *Backend::nextShown(const Ipod *leaving) const
{
    Ipod *fallback = nullptr;
    for (const auto &ipod : m_ipods) {
        if (ipod.get() == leaving || ipod->state == "ejecting")
            continue;
        if (ipod->state == "ready")
            return ipod.get();
        if (!fallback)
            fallback = ipod.get();
    }
    return fallback;
}

void Backend::setCurrent(Ipod *ipod)
{
    if (ipod == m_current)
        return;
    if (m_current) {
        m_current->view = m_view;
        m_current->viewId = m_viewId;
    }
    m_current = ipod;
    m_arrived.clear();
    m_view = ipod ? ipod->view : QStringLiteral("songs");
    m_viewId = ipod ? ipod->viewId : QString();
    // Back where it was, if that's still there.
    if (m_view == "playlist" && !findPlaylist(m_viewId.toULongLong())) {
        m_view = QStringLiteral("songs");
        m_viewId.clear();
    }
    if (m_view == "album" && !groupAlbums(currentTracks()).artists.contains(m_viewId)) {
        m_view = QStringLiteral("albums");
        m_viewId.clear();
    }
    const QString prefix = ipod ? ipod->artPrefix() : QString();
    m_songs.setStore(&currentTracks(), prefix);
    m_albums.clear(prefix);
    m_playlistModel.setSource(&currentPlaylists(), &currentTracks());
    if (ipod) {
        m_state.clear();
        m_problem.clear();
        m_ejectedName.clear();
    }
    refreshNow();
    emit stateChanged();
    emit deviceChanged();
    emit progressChanged();
    emit saveStateChanged();
    emit undoChanged();
    updateIpodList();
}

void Backend::selectIpod(const QString &mount)
{
    Ipod *ipod = find(mount);
    if (ipod && ipod->state != "ejecting")
        setCurrent(ipod);
}

void Backend::nextIpod(int step)
{
    QVector<Ipod *> shown;
    for (const auto &ipod : m_ipods)
        if (ipod->state != "ejecting")
            shown.append(ipod.get());
    if (shown.size() < 2)
        return;
    const int at = int(shown.indexOf(m_current));
    const int n = int(shown.size());
    setCurrent(shown[((at < 0 ? 0 : at) + step % n + n) % n]);
}

void Backend::openSession(Ipod *ipod)
{
    const int number = ipod->number;
    ipod->thread = new QThread(this);
    ipod->thread->setObjectName(QStringLiteral("omapod-session-%1").arg(number));
    auto *session = new Session(ipod->mount.mountpoint, ipod->mount.id, m_dataDirectory, m_cacheDirectory,
                                ipod->mount.usbProduct);
    session->moveToThread(ipod->thread);
    ipod->session = session;
    m_art->setSession(number, session);

    connect(session, &Session::opened, this,
            [this, number, session](const DeviceInfo &device, const QVector<Track> &tracks,
                                    const QVector<Playlist> &playlists) {
                Ipod *ipod = sessionIpod(number, session);
                if (!ipod)
                    return;
                ipod->device = device;
                if (ipod->device.name.isEmpty())
                    ipod->device.name = ipod->mount.label;
                for (const Track &track : tracks) {
                    ipod->tracks.insert(track.dbid, track);
                    indexTrack(ipod, track);
                }
                ipod->playlists = playlists;
                ipod->state = QStringLiteral("ready");
                if (ipod == m_current) {
                    refreshNow();
                    emit stateChanged();
                    emit deviceChanged();
                } else {
                    emit toast(tr("%1 is plugged in too").arg(ipod->name()));
                }
                updateIpodList();
            });
    connect(session, &Session::openFailed, this, [this, number, session](const QString &message) {
        Ipod *ipod = sessionIpod(number, session);
        if (!ipod)
            return;
        ipod->state = QStringLiteral("failed");
        ipod->problem = tr("Couldn't read this iPod's music: %1").arg(message);
        if (ipod == m_current)
            emit stateChanged();
        else
            emit toast(tr("Couldn't read %1's music: %2").arg(ipod->name(), message));
        updateIpodList();
    });
    connect(session, &Session::progress, this, [this, number, session](int done, int total, const QString &current) {
        Ipod *ipod = sessionIpod(number, session);
        if (!ipod)
            return;
        ipod->addDone = done;
        ipod->addTotal = total;
        if (!current.isEmpty())
            ipod->addCurrent = current;
        emit progressChanged();
        updateIpodList();
    });
    connect(session, &Session::added, this, [this, number, session](int job, const QString &source, const Track &track) {
        Ipod *ipod = sessionIpod(number, session);
        if (!ipod)
            return;
        ipod->tracks.insert(track.dbid, track);
        indexTrack(ipod, track);
        const quint64 playlist = ipod->jobPlaylist.value(job);
        if (playlist) {
            // Not an undo step of its own: added to every saved state too, so
            // undoing something else doesn't take the new song back out.
            auto append = [&](QVector<Playlist> &lists) {
                for (Playlist &p : lists)
                    if (p.id == playlist)
                        p.tracks.append(track.dbid);
            };
            append(ipod->playlists);
            for (UndoStep &step : ipod->undo)
                append(step.playlists);
            for (UndoStep &step : ipod->redo)
                append(step.playlists);
            ++ipod->generation;
            ipod->pushPending = true;
            m_push.start();
        }
        ipod->tracksUnsaved = true;
        addFinished(ipod, source);
        if (ipod == m_current) {
            m_arrived.append(QString::number(track.dbid));
            m_arrivedTimer.start();
            scheduleRefresh();
            emit saveStateChanged();
        }
    });
    connect(session, &Session::skipped, this, [this, number, session](int job, const QString &source, quint64 existing) {
        Ipod *ipod = sessionIpod(number, session);
        if (!ipod)
            return;
        const quint64 playlist = ipod->jobPlaylist.value(job);
        for (Playlist &p : ipod->playlists) {
            // Already on the iPod: the one there goes in the playlist.
            if (playlist && p.id == playlist && !p.tracks.contains(existing)) {
                p.tracks.append(existing);
                ++ipod->generation;
                ipod->pushPending = true;
                m_push.start();
                if (ipod == m_current)
                    scheduleRefresh();
            }
        }
        addFinished(ipod, source);
    });
    connect(session, &Session::addFailed, this,
            [this, number, session](int, const QString &source, const QString &reason) {
                Ipod *ipod = sessionIpod(number, session);
                if (!ipod)
                    return;
                qWarning("omapod: %s: %s", qPrintable(source), qPrintable(reason));
                addFinished(ipod, source);
            });
    connect(session, &Session::addsFinished, this,
            [this, number, session](int added, int skipped, int failed, const QString &stopReason) {
                Ipod *ipod = sessionIpod(number, session);
                if (!ipod)
                    return;
                ipod->addDone = ipod->addTotal = 0;
                ipod->addCurrent.clear();
                ipod->pendingBytes = 0;
                ipod->estimates.clear();
                ipod->jobPlaylist.clear();
                emit progressChanged();
                updateIpodList();
                QStringList parts;
                if (added)
                    parts << tr("Added %n songs", "", added);
                if (skipped)
                    parts << tr("%n already there", "", skipped);
                if (failed)
                    parts << tr("%n couldn't be added", "", failed);
                if (!stopReason.isEmpty())
                    parts.prepend(stopReason);
                // With more than one iPod, which one it was.
                if (!parts.isEmpty() && m_ipods.size() > 1)
                    parts.prepend(ipod->name());
                if (!parts.isEmpty())
                    emit toast(parts.join(QStringLiteral(" · ")));
            });
    connect(session, &Session::savingChanged, this, [this, number, session](bool saving) {
        Ipod *ipod = sessionIpod(number, session);
        if (!ipod)
            return;
        ipod->saving = saving;
        if (ipod == m_current)
            emit saveStateChanged();
        updateIpodList();
    });
    connect(session, &Session::saved, this, [this, number, session](int generation) {
        Ipod *ipod = sessionIpod(number, session);
        if (!ipod)
            return;
        ipod->savedGeneration = generation;
        ipod->tracksUnsaved = false;
        ipod->saveError.clear();
        if (ipod == m_current)
            emit saveStateChanged();
        updateIpodList();
    });
    connect(session, &Session::saveFailed, this, [this, number, session](const QString &message) {
        Ipod *ipod = sessionIpod(number, session);
        if (!ipod)
            return;
        const bool fresh = message != ipod->saveError;
        ipod->saveError = message;
        if (ipod == m_current)
            emit saveStateChanged();
        updateIpodList();
        if (fresh)
            emit toast(ipod == m_current ? message : tr("%1: %2").arg(ipod->name(), message));
    });
    connect(session, &Session::spaceChanged, this, [this, number, session](qint64 total, qint64 free) {
        Ipod *ipod = sessionIpod(number, session);
        if (!ipod)
            return;
        ipod->total = total;
        ipod->free = free;
        if (ipod == m_current)
            emit spaceChanged();
        updateIpodList();
    });

    ipod->thread->start();
    QMetaObject::invokeMethod(session, &Session::open, Qt::QueuedConnection);
}

void Backend::closeSession(Ipod *ipod, bool wait, bool reportFailure, const std::function<void()> &whenClosed)
{
    if (!ipod->session) {
        if (whenClosed)
            whenClosed();
        return;
    }
    m_art->setSession(ipod->number, nullptr);
    Session *session = ipod->session;
    QThread *thread = ipod->thread;
    ipod->session = nullptr;
    ipod->thread = nullptr;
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
        if (whenClosed)
            whenClosed();
    } else {
        // Connected before the session is asked to close, so its end can't
        // slip past.
        if (whenClosed)
            connect(thread, &QThread::finished, this, whenClosed);
        connect(session, &Session::closed, thread, &QThread::quit);
        connect(thread, &QThread::finished, session, &QObject::deleteLater);
        connect(thread, &QThread::finished, thread, &QObject::deleteLater);
        QMetaObject::invokeMethod(session, &Session::close, Qt::QueuedConnection);
    }
    ipod->addDone = ipod->addTotal = 0;
    ipod->pendingBytes = 0;
    ipod->estimates.clear();
    ipod->jobPlaylist.clear();
    ipod->saving = false;
    emit progressChanged();
    if (ipod == m_current)
        emit saveStateChanged();
}

void Backend::eject()
{
    if (m_current)
        ejectIpod(m_current->mount.mountpoint);
}

void Backend::ejectIpod(const QString &mountpoint)
{
    Ipod *ipod = find(mountpoint);
    if (!ipod || (ipod->state != "ready" && ipod->state != "failed"))
        return;
    m_push.stop();
    pushPlaylists();
    ipod->state = QStringLiteral("ejecting");
    // Another iPod takes the window while this one goes; alone, the window
    // shows it going.
    if (ipod == m_current) {
        if (Ipod *next = nextShown(ipod))
            setCurrent(next);
        else
            emit stateChanged();
    }
    updateIpodList();
    // The window stays responsive while the last changes are written; the
    // disk is unmounted once the session has closed.
    const IpodMount mount = ipod->mount;
    closeSession(ipod, false, true, [this, mount] { m_devices.eject(mount); });
}

void Backend::deviceEjected(const QString &mountpoint, const QString &error)
{
    Ipod *ipod = find(mountpoint);
    const QString name = ipod ? ipod->name() : QFileInfo(mountpoint).fileName();
    const bool alone = !ipod || nextShown(ipod) == nullptr;
    if (ipod) {
        // Still the window's when nothing else is plugged in: it says it's gone.
        if (error.isEmpty() && alone) {
            m_state = QStringLiteral("ejected");
            m_ejectedName = name;
        }
        removeIpod(ipod);
    }
    if (!error.isEmpty()) {
        emit toast(tr("Couldn't eject %1: %2").arg(name, error));
        // Still mounted, so it opens again.
        devicesChanged();
        return;
    }
    if (alone)
        emit stateChanged();
    else
        emit toast(tr("%1 is safe to unplug").arg(name));
}

void Backend::finish()
{
    m_push.stop();
    pushPlaylists();
    for (const auto &ipod : m_ipods)
        closeSession(ipod.get(), true, false);
}

void Backend::renameIpod(const QString &name)
{
    const QString trimmed = name.trimmed();
    if (!m_current || !m_current->session || trimmed.isEmpty() || trimmed == m_current->device.name)
        return;
    m_current->device.name = trimmed;
    m_current->tracksUnsaved = true;
    QMetaObject::invokeMethod(m_current->session, [session = m_current->session, trimmed] { session->rename(trimmed); },
                              Qt::QueuedConnection);
    emit deviceChanged();
    emit saveStateChanged();
    updateIpodList();
}

// ---- adding

void Backend::addMusic()
{
    if (state() == "ready" && m_picker) {
        m_pickTarget = currentMount();
        m_picker->openMusic();
    }
}

void Backend::addFolder()
{
    if (state() == "ready" && m_picker) {
        m_pickTarget = currentMount();
        m_picker->openFolder();
    }
}

void Backend::addUrls(const QList<QUrl> &urls, const QString &playlistId)
{
    QStringList paths;
    for (const QUrl &url : urls)
        if (url.isLocalFile())
            paths.append(url.toLocalFile());
    addPaths(paths, playlistId);
}

void Backend::addUrlsToIpod(const QString &mount, const QList<QUrl> &urls)
{
    Ipod *ipod = find(mount);
    if (!ipod) {
        emit toast(tr("That iPod is gone"));
        return;
    }
    QStringList paths;
    for (const QUrl &url : urls)
        if (url.isLocalFile())
            paths.append(url.toLocalFile());
    addPathsTo(ipod, paths, {});
}

void Backend::addPaths(const QStringList &paths, const QString &playlistId)
{
    addPathsTo(m_current, paths, playlistId);
}

bool Backend::canAddTo(const Ipod *ipod)
{
    if (!ipod || !ipod->session || ipod->state != "ready") {
        emit toast(ipod ? tr("%1 isn't ready yet").arg(ipod->name()) : tr("Plug in an iPod first"));
        return false;
    }
    if (!ipod->mount.writable) {
        emit toast(tr("%1 is mounted read-only, so nothing can be added.").arg(ipod->name()));
        return false;
    }
    if (!m_missingTool.isEmpty()) {
        emit toast(tr("%1 isn't installed, so music can't be added.").arg(m_missingTool));
        return false;
    }
    return true;
}

void Backend::addPathsTo(Ipod *ipod, const QStringList &paths, const QString &playlistId)
{
    if (!canAddTo(ipod))
        return;
    const QStringList files = Media::musicFiles(paths);
    if (files.isEmpty()) {
        emit toast(tr("There's no music there"));
        return;
    }
    const int job = ++m_nextJob;
    if (!playlistId.isEmpty() && ipod->device.playlists)
        ipod->jobPlaylist.insert(job, playlistId.toULongLong());
    for (const QString &file : files) {
        const double estimate = estimateOnIpod(file, ipod->device.lossless);
        ipod->estimates[file] += estimate;
        ipod->pendingBytes += estimate;
    }
    ipod->addTotal += files.size();
    emit progressChanged();
    updateIpodList();
    QMetaObject::invokeMethod(ipod->session, [session = ipod->session, job, files] { session->add(job, files); },
                              Qt::QueuedConnection);
}

void Backend::copyToIpod(const QString &mount, const QStringList &ids)
{
    Ipod *source = m_current;
    Ipod *target = find(mount);
    if (!source || !source->session || target == source || !canAddTo(target))
        return;
    QList<quint64> dbids;
    int others = 0;
    for (const QString &id : ids) {
        const auto it = source->tracks.constFind(id.toULongLong());
        if (it == source->tracks.constEnd())
            continue;
        // Podcasts and videos have places of their own on an iPod that
        // copying doesn't make.
        if (it->isMusic() || it->isAudiobook())
            dbids.append(it->dbid);
        else
            ++others;
    }
    if (dbids.isEmpty()) {
        if (others)
            emit toast(tr("Only songs and audiobooks can be copied to another iPod"));
        return;
    }
    // The files and what's known about them come from the source iPod's own
    // thread, then go to the target's.
    const int number = target->number;
    QPointer<Session> from = source->session;
    QMetaObject::invokeMethod(
        from,
        [this, from, dbids, number] {
            if (!from)
                return;
            const QVector<CopySource> sources = from->copySources(dbids);
            QMetaObject::invokeMethod(this, [this, sources, number] { startCopy(number, sources); },
                                      Qt::QueuedConnection);
        },
        Qt::QueuedConnection);
    emit toast(tr("Copying %n songs to %1", "", int(dbids.size())).arg(target->name()));
}

void Backend::startCopy(int number, const QVector<CopySource> &sources)
{
    Ipod *ipod = byNumber(number);
    if (!ipod || !ipod->session || ipod->state != "ready")
        return;
    if (sources.isEmpty()) {
        emit toast(tr("Those songs' files couldn't be found"));
        return;
    }
    const int job = ++m_nextJob;
    for (const CopySource &source : sources) {
        const double estimate = estimateOnIpod(source.file, ipod->device.lossless);
        ipod->estimates[source.file] += estimate;
        ipod->pendingBytes += estimate;
    }
    ipod->addTotal += int(sources.size());
    emit progressChanged();
    updateIpodList();
    QMetaObject::invokeMethod(
        ipod->session, [session = ipod->session, job, sources] { session->addCopies(job, sources); },
        Qt::QueuedConnection);
}

void Backend::addFinished(Ipod *ipod, const QString &source)
{
    const auto it = ipod->estimates.find(source);
    if (it != ipod->estimates.end()) {
        ipod->pendingBytes = qMax(0.0, ipod->pendingBytes - it.value());
        ipod->estimates.erase(it);
        if (ipod == m_current)
            emit progressChanged();
    }
}

void Backend::cancelAdding()
{
    if (!m_current || !m_current->session)
        return;
    m_current->session->requestCancel();
    QMetaObject::invokeMethod(m_current->session, &Session::cancelAdds, Qt::QueuedConnection);
}

// ---- removing

void Backend::removeFromIpod(const QStringList &ids)
{
    Ipod *ipod = m_current;
    if (!ipod || !ipod->session || ids.isEmpty())
        return;
    QList<quint64> dbids;
    for (const QString &id : ids) {
        const quint64 dbid = id.toULongLong();
        if (ipod->tracks.remove(dbid)) {
            ipod->searchText.remove(dbid);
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
    strip(ipod->playlists);
    for (UndoStep &step : ipod->undo)
        strip(step.playlists);
    for (UndoStep &step : ipod->redo)
        strip(step.playlists);
    ++ipod->generation;
    ipod->tracksUnsaved = true;
    ipod->pushPending = true;
    QMetaObject::invokeMethod(ipod->session, [session = ipod->session, dbids] { session->remove(dbids); },
                              Qt::QueuedConnection);
    m_push.start();
    emit toast(tr("Removed %n songs from the iPod", "", dbids.size()));
    if (m_view == "album" && !groupAlbums(ipod->tracks).artists.contains(m_viewId))
        showView("albums");
    scheduleRefresh();
    emit saveStateChanged();
    updateIpodList();
}

// ---- playlists

Playlist *Backend::findPlaylist(quint64 id)
{
    if (!m_current)
        return nullptr;
    for (Playlist &playlist : m_current->playlists)
        if (playlist.id == id)
            return &playlist;
    return nullptr;
}

QString Backend::playlistName(const QString &id) const
{
    for (const Playlist &playlist : currentPlaylists())
        if (playlist.id == id.toULongLong())
            return playlist.name;
    return {};
}

QString Backend::nextPlaylistName() const
{
    QSet<QString> names;
    for (const Playlist &playlist : currentPlaylists())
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
    if (!m_current)
        return;
    const QVector<Playlist> before = m_current->playlists;
    change(m_current->playlists);
    if (m_current->playlists == before)
        return;
    m_current->undo.append({before});
    if (m_current->undo.size() > 200)
        m_current->undo.removeFirst();
    m_current->redo.clear();
    playlistsEdited();
}

void Backend::playlistsEdited()
{
    ++m_current->generation;
    m_current->pushPending = true;
    m_push.start();
    if (m_view == "playlist" && !findPlaylist(m_viewId.toULongLong()))
        showView("songs");
    // At once, so the list changes in the same frame as the edit.
    refreshNow();
    emit undoChanged();
    emit saveStateChanged();
    updateIpodList();
}

void Backend::pushPlaylists()
{
    for (const auto &ipod : m_ipods) {
        if (!ipod->pushPending || !ipod->session)
            continue;
        ipod->pushPending = false;
        QMetaObject::invokeMethod(
            ipod->session,
            [session = ipod->session, playlists = ipod->playlists, generation = ipod->generation] {
                session->setPlaylists(playlists, generation);
            },
            Qt::QueuedConnection);
    }
}

QString Backend::createPlaylist(const QString &name, const QStringList &ids)
{
    if (!m_current || !m_current->session || !m_current->device.playlists)
        return {};
    quint64 id = 0;
    while (!id || findPlaylist(id))
        id = QRandomGenerator::global()->generate64() >> 1;
    Playlist playlist;
    playlist.id = id;
    playlist.name = name.trimmed().isEmpty() ? nextPlaylistName() : name.trimmed();
    for (const QString &song : ids) {
        const quint64 dbid = song.toULongLong();
        if (m_current->tracks.contains(dbid))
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
                if (m_current->tracks.contains(dbid) && !p.tracks.contains(dbid)) {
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
    if (!m_current || m_current->undo.isEmpty())
        return;
    m_current->redo.append({m_current->playlists});
    m_current->playlists = m_current->undo.takeLast().playlists;
    playlistsEdited();
}

void Backend::redo()
{
    if (!m_current || m_current->redo.isEmpty())
        return;
    m_current->undo.append({m_current->playlists});
    m_current->playlists = m_current->redo.takeLast().playlists;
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
    return art ? m_albums.artPrefix() + QString::number(art) : QString();
}

int Backend::viewYear() const
{
    return m_view == "album" ? m_albums.album(m_viewId).year : 0;
}

bool Backend::viewSeveralArtists() const
{
    return m_view == "album" && m_albums.album(m_viewId).severalArtists;
}

void Backend::indexTrack(Ipod *ipod, const Track &t)
{
    ipod->searchText.insert(t.dbid, Order::folded(QStringList{t.title, t.artist, t.album, t.albumArtist, t.genre,
                                                              t.composer}
                                                      .join(QChar(0x1f))));
}

bool Backend::matches(const Track &track) const
{
    if (m_query.trimmed().isEmpty())
        return true;
    if (!m_current)
        return false;
    const QString text = m_current->searchText.value(track.dbid);
    static const QRegularExpression space(R"(\s+)");
    for (const QString &word : Order::folded(m_query).split(space, Qt::SkipEmptyParts))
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
    const QHash<quint64, Track> &tracks = currentTracks();
    QVector<quint64> rows;
    if (m_view == "playlist") {
        for (const Playlist &p : currentPlaylists()) {
            if (p.id != m_viewId.toULongLong())
                continue;
            for (const quint64 dbid : p.tracks) {
                const auto it = tracks.constFind(dbid);
                if (it != tracks.constEnd() && matches(*it))
                    rows.append(dbid);
            }
        }
        return rows;
    }
    if (m_view == "albums")
        return rows;

    // An album's songs go in its own order; everything else by artist.
    const bool album = m_view == "album";
    const AlbumGroups groups = album ? groupAlbums(tracks) : AlbumGroups();
    QVector<std::pair<QString, quint64>> keyed;
    for (const Track &t : tracks) {
        bool wanted = false;
        if (m_view == "songs")
            wanted = t.isMusic();
        else if (m_view == "audiobooks")
            wanted = t.isAudiobook();
        else if (m_view == "podcasts")
            wanted = t.isPodcast();
        else if (m_view == "videos")
            wanted = t.isVideo();
        else if (album)
            wanted = t.isMusic() && groups.keyOf(t) == m_viewId;
        if (wanted && matches(t))
            keyed.append({album ? Order::albumKey(t) : Order::songKey(t), t.dbid});
    }
    std::sort(keyed.begin(), keyed.end());
    rows.reserve(keyed.size());
    for (const auto &[key, dbid] : keyed)
        rows.append(dbid);
    return rows;
}

QStringList Backend::albumSongIds(const QString &key) const
{
    const AlbumGroups groups = groupAlbums(currentTracks());
    QVector<std::pair<QString, quint64>> keyed;
    for (const Track &t : currentTracks()) {
        if (t.isMusic() && groups.keyOf(t) == key)
            keyed.append({Order::albumKey(t), t.dbid});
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
    QHash<QString, QString> firstArtist;
    QSet<QString> matching;
    const AlbumGroups groups = groupAlbums(currentTracks());
    for (const Track &t : currentTracks()) {
        if (!t.isMusic())
            continue;
        const QString key = groups.keyOf(t);
        Album &album = albums[key];
        if (album.key.isEmpty()) {
            album.key = key;
            album.title = t.album;
            album.artist = groups.artists.value(key);
            // Under its album artist's sort name when it's that artist's.
            const bool own = Order::folded(album.artist) == Order::folded(t.albumOwner());
            sortKeys.insert(key, Order::artistKey(own && !t.sortAlbumArtist.isEmpty() ? t.sortAlbumArtist : album.artist));
        }
        const QString artist = Order::folded(t.artist);
        if (!firstArtist.contains(key))
            firstArtist.insert(key, artist);
        else if (firstArtist.value(key) != artist)
            album.severalArtists = true;
        album.year = qMax(album.year, t.year);
        album.count += 1;
        album.lengthMs += t.lengthMs;
        if (t.hasArtwork) {
            const QString order = Order::albumKey(t);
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
        return Order::folded(a.title) < Order::folded(b.title);
    });
    return out;
}

void Backend::refreshNow()
{
    m_refresh.stop();
    for (int i = 0; i < 4; ++i)
        m_counts[i] = m_bytes[i] = 0;
    // Counted whatever the search, so the sidebar says what's on the iPod.
    for (const Track &t : currentTracks()) {
        const int kind = t.isAudiobook() ? 1 : t.isPodcast() ? 2 : t.isVideo() ? 3 : 0;
        ++m_counts[kind];
        m_bytes[kind] += t.size;
    }
    m_albumCount = groupAlbums(currentTracks()).artists.size();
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
    const qint64 total = m_current ? m_current->total : 0;
    const qint64 free = m_current ? m_current->free : 0;
    const qint64 used = qMax<qint64>(0, total - free);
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
