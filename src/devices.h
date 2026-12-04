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
    QString device;  // The partition, /dev/sdb2 (a shuffle's whole disk, /dev/sdb); empty for a folder.
    QString id;      // Serial number, or a stand-in made from the mount.
    QString label;
    int usbProduct = 0;  // Apple's USB product id; 0 for a folder.
    bool writable = true;

    bool operator==(const IpodMount &other) const
    {
        return mountpoint == other.mountpoint && device == other.device && id == other.id
               && usbProduct == other.usbProduct && writable == other.writable;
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
    // The USB product id of the Apple device a disk or partition is on, from
    // sysfs; 0 when it isn't one.
    static int usbProduct(const QString &device, const QString &sysfs = QStringLiteral("/sys"));
    // The iPod disks and partitions plugged in, from `lsblk -J -l -o
    // PATH,PKNAME,TYPE,FSTYPE,LABEL,MOUNTPOINT,MODEL,VENDOR`: a path and its
    // label, and whether it's mounted. Most iPods have a partition; a shuffle
    // has its file system on the whole disk.
    struct BlockDevice {
        QString path;
        QString label;
        bool mounted = false;
    };
    static QVector<BlockDevice> parseBlockDevices(const QByteArray &json);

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
    void holdUnmounted(const QString &device);

    QVector<IpodMount> m_ipods;
    QStringList m_extra;
    bool m_onlyExtra = false;
    QSet<QString> m_present;  // iPod partitions plugged in, mounted or not.
    QSet<QString> m_tried;    // Partitions mounted for the user since plugged in.
    QSet<QString> m_held;     // Partitions ejected since plugged in, left unmounted.
    QString m_mounting;
    QProcess *m_lsblk = nullptr;
    bool m_lsblkAgain = false;
    QTimer m_poll;
    QTimer m_debounce;
    QSocketNotifier *m_mountNotifier = nullptr;
    int m_mountFd = -1;
    QFileSystemWatcher m_devices;
};
