#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QSet>
#include <QSocketNotifier>
#include <QStringList>
#include <QTimer>
#include <QVector>

class QProcess;

struct IpodMount {
    QString mountpoint;
    QString device;  // The partition, /dev/sdb2; empty for a folder.
    QString id;      // Serial number, or a stand-in made from the mount.
    QString label;
    bool writable = true;

    bool operator==(const IpodMount &other) const
    {
        return mountpoint == other.mountpoint && device == other.device && id == other.id
               && writable == other.writable;
    }
};

// Finds iPods: mounted ones by their iPod_Control folder, and plugged-in ones
// that aren't mounted yet, which it mounts (once each time they're plugged
// in, so one unmounted elsewhere stays that way). Ejecting unmounts and powers
// the iPod down, so it says it's safe to unplug.
class DeviceWatcher : public QObject {
    Q_OBJECT

public:
    explicit DeviceWatcher(QObject *parent = nullptr);
    ~DeviceWatcher() override;

    // Folders treated as mounted iPods ($OMAPOD_EXTRA_MOUNTS), for trying
    // things on a copy of one; with onlyExtra the real mounts are ignored.
    void setExtraMounts(const QStringList &folders, bool onlyExtra);

    QVector<IpodMount> ipods() const { return m_ipods; }
    void eject(const IpodMount &ipod);

    static QString ipodId(const QString &mountpoint);
    static QVector<IpodMount> parseMountinfo(const QByteArray &mountinfo);
    static QString unescape(const QString &field);

public slots:
    void rescan();

signals:
    void changed();
    void mountingChanged(const QString &label);
    void problem(const QString &message);
    void ejected(const QString &mountpoint, const QString &error);

private:
    void scanBlockDevices();
    void blockDevicesScanned(const QByteArray &json);

    QVector<IpodMount> m_ipods;
    QStringList m_extra;
    bool m_onlyExtra = false;
    QSet<QString> m_present;  // iPod partitions plugged in, mounted or not.
    QSet<QString> m_tried;    // Partitions mounted for the user since plugged in.
    QString m_mounting;
    QProcess *m_lsblk = nullptr;
    bool m_lsblkAgain = false;
    QTimer m_poll;
    QTimer m_debounce;
    QSocketNotifier *m_mountNotifier = nullptr;
    int m_mountFd = -1;
    QFileSystemWatcher m_devices;
};
