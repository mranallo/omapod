#pragma once

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>

#include "track.h"

// libgpod's types, declared here so its GLib headers (which clash with Qt's
// `signals` keyword) stay inside ipoddb.cpp.
typedef struct _Itdb_iTunesDB Itdb_iTunesDB;
typedef struct _Itdb_Track Itdb_Track;

// An iPod's music database, read into memory through libgpod. Not thread
// safe: one thread owns it (the Session's), and everything else asks there.
class IpodDb {
public:
    IpodDb() = default;
    ~IpodDb();
    IpodDb(const IpodDb &) = delete;
    IpodDb &operator=(const IpodDb &) = delete;

    // Sets up an empty iPod in a folder, the way a restore leaves one. Tests
    // and the agent commands use it; the app never formats a real iPod.
    static bool initialize(const QString &folder, const QString &modelNumber, const QString &name, QString *error);

    // `usbProduct` is the iPod's USB product id, when it's plugged in: it
    // tells a shuffle's generation, which its own files may not.
    bool open(const QString &mountpoint, QString *error, int usbProduct = 0);
    void close();
    bool isOpen() const { return m_db != nullptr; }
    QString mountpoint() const { return m_mountpoint; }

    DeviceInfo device() const;
    QString name() const;
    void rename(const QString &name);

    QVector<Track> tracks() const;
    // The playlists the user made, in the iPod's order. The master playlist,
    // the podcasts list and smart playlists are the iPod's own and stay out.
    QVector<Playlist> playlists() const;
    bool hasTrack(quint64 dbid) const { return m_byId.contains(dbid); }
    Track track(quint64 dbid) const;

    // Copies a file onto the iPod as a new track described by `meta`, with
    // its artwork when there is some. Returns the track with its new dbid,
    // or dbid 0 and an error.
    Track addTrack(const Track &meta, const QString &file, const QByteArray &artwork, QString *error,
                   QString *warning);

    // Takes tracks out of the database and every playlist. Their files are
    // returned rather than deleted: they go only once the database that no
    // longer mentions them is written.
    QStringList removeTracks(const QList<quint64> &dbids);

    // Brings the user's playlists in line with `wanted`: creates, renames,
    // refills, reorders and deletes. Tracks no longer on the iPod are skipped.
    void setPlaylists(const QVector<Playlist> &wanted);

    bool write(QString *error);

    QString trackFile(quint64 dbid) const;
    QImage artwork(quint64 dbid) const;

private:
    Track describe(Itdb_Track *track) const;
    QString fileOf(Itdb_Track *track) const;
    void index();
    static QByteArray shuffleModel(const QString &mountpoint, int usbProduct);
    bool isEarlyShuffle() const;
    void orderForShuffle();
    bool fixShuffleDb(QString *error);

    Itdb_iTunesDB *m_db = nullptr;
    QString m_mountpoint;
    bool m_identified = false;  // Told what it is from its USB id; not saved yet.
    QHash<quint64, Itdb_Track *> m_byId;
};
