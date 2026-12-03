#pragma once

#include <QDateTime>
#include <QFutureWatcher>
#include <QHash>
#include <QMutex>
#include <QImage>
#include <QList>
#include <QObject>
#include <QQueue>
#include <QThreadPool>
#include <QTimer>
#include <QVector>
#include <atomic>
#include <memory>

#include "ipoddb.h"
#include "media.h"
#include "track.h"

// A song on one iPod on its way to another: its file there, what that iPod's
// database says about it, and its artwork from there.
struct CopySource {
    QString file;
    Track meta;
    QByteArray artwork;
};

// A file on its way onto the iPod: probed, converted when it has to be, and
// its artwork found. Done on the thread pool, several at a time.
struct Prepared {
    int job = 0;
    QString source;
    QString file;  // What gets copied: the source, or a converted copy.
    bool temporary = false;
    Track meta;
    QByteArray artwork;
    QString error;
    quint64 duplicateOf = 0;
};

// One open iPod. Lives on its own thread and owns the database there, so the
// window never waits on the iPod's disk. Songs are added in order, a few
// prepared at once; changes are written shortly after they're made, and
// before every write of a session the database is backed up.
class Session : public QObject {
    Q_OBJECT

public:
    Session(const QString &mountpoint, const QString &id, const QString &dataDirectory,
            const QString &cacheDirectory, int usbProduct = 0, QObject *parent = nullptr);
    ~Session() override;

    // Safe from any thread: stops adding as soon as it can.
    void requestCancel() { m_cancel = true; }
    // Runs on the session's thread (the art provider calls it there).
    QImage artwork(quint64 dbid);
    // Runs on the session's thread: the songs' files and what's known about
    // them, for copying them onto another iPod.
    QVector<CopySource> copySources(const QList<quint64> &dbids);

    QString mountpoint() const { return m_mountpoint; }

    // How long the window waits after a change before writing it.
    static constexpr int WriteDelayMs = 700;
    static constexpr int WriteEveryTracks = 10;
    static constexpr int WriteEverySeconds = 20;
    static constexpr int BackupsKept = 10;
    // Room left free for the database; a small iPod (a shuffle) keeps less.
    static constexpr qint64 SpareBytes = 32ll * 1024 * 1024;
    static qint64 spareFor(qint64 capacity) { return qMin(SpareBytes, capacity / 64); }

public slots:
    void open();
    void add(int job, const QStringList &paths);
    // Songs from another iPod, added as they were there.
    void addCopies(int job, const QVector<CopySource> &sources);
    void cancelAdds();
    void remove(const QList<quint64> &dbids);
    void setPlaylists(const QVector<Playlist> &playlists, int generation);
    void rename(const QString &name);
    // Writes now whatever isn't written yet.
    void flush();
    void close();

signals:
    void opened(const DeviceInfo &device, const QVector<Track> &tracks, const QVector<Playlist> &playlists);
    void openFailed(const QString &message);
    void progress(int done, int total, const QString &current);
    void added(int job, const QString &source, const Track &track);
    void skipped(int job, const QString &source, quint64 existing);
    void addFailed(int job, const QString &source, const QString &reason);
    void addsFinished(int added, int skipped, int failed, const QString &stopReason);
    void removed(const QList<quint64> &dbids);
    void savingChanged(bool saving);
    void saved(int generation);
    void saveFailed(const QString &message);
    void spaceChanged(qint64 total, qint64 free);
    void closed();

private:
    struct InFlight {
        std::shared_ptr<QFutureWatcher<Prepared>> watcher;
    };
    struct Queued {
        int job = 0;
        QString path;
        std::shared_ptr<const CopySource> copy;
    };

    void fill();
    void commitReady();
    void commit(Prepared prepared);
    void finishAdds(const QString &stopReason);
    void dirty();
    bool writeNow();
    void backupOnce();
    void reportSpace();
    QByteArray signature() const;
    Prepared prepare(const Queued &queued, int serial) const;
    quint64 knownDuplicate(const Track &meta) const;
    void remember(const Track &track);

    QString m_mountpoint;
    QString m_id;
    QString m_dataDirectory;
    QString m_workDirectory;
    int m_usbProduct = 0;
    IpodDb m_db;
    bool m_open = false;
    bool m_artworkSupported = false;
    bool m_lossless = true;
    qint64 m_spare = SpareBytes;

    QQueue<Queued> m_queue;
    QList<InFlight> m_inflight;
    QThreadPool m_pool;
    std::atomic<bool> m_cancel{false};
    bool m_full = false;
    int m_total = 0;
    int m_done = 0;
    int m_added = 0;
    int m_skipped = 0;
    int m_failed = 0;
    int m_serial = 0;

    // Title, artist and album to the lengths and ids of songs with them; read
    // by the pool, so guarded.
    mutable QMutex m_knownMutex;
    QHash<QString, QList<QPair<int, quint64>>> m_known;

    QVector<Playlist> m_playlists;
    bool m_playlistsChanged = false;
    int m_generation = 0;
    bool m_dirty = false;
    int m_unwritten = 0;
    QDateTime m_lastWrite;
    QStringList m_filesToDelete;
    bool m_backedUp = false;
    QByteArray m_signature;
    QString m_writeBlocked;
    QTimer *m_writeTimer = nullptr;
};
