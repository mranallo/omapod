#include "devices.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <fcntl.h>
#include <unistd.h>

namespace {
const QStringList ipodFileSystems = {"vfat", "msdos", "hfsplus", "hfs", "exfat"};

bool isIpodFolder(const QString &mountpoint)
{
    return QFileInfo(mountpoint + "/iPod_Control").isDir();
}
}

DeviceWatcher::DeviceWatcher(QObject *parent) : QObject(parent)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(150);
    connect(&m_debounce, &QTimer::timeout, this, &DeviceWatcher::rescan);

    // The kernel flags the mount table when anything is mounted or unmounted.
    m_mountFd = ::open("/proc/self/mountinfo", O_RDONLY | O_CLOEXEC);
    if (m_mountFd >= 0) {
        m_mountNotifier = new QSocketNotifier(m_mountFd, QSocketNotifier::Exception, this);
        connect(m_mountNotifier, &QSocketNotifier::activated, this, [this] { m_debounce.start(); });
    }
    // A plugged-in disk shows up under /dev/disk before anything mounts it.
    for (const char *folder : {"/dev/disk/by-id", "/dev/disk/by-path"}) {
        if (QFileInfo(QLatin1String(folder)).isDir())
            m_devices.addPath(QLatin1String(folder));
    }
    connect(&m_devices, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    // A slow fallback for systems where neither signal arrives.
    m_poll.setInterval(4000);
    connect(&m_poll, &QTimer::timeout, this, &DeviceWatcher::rescan);
    m_poll.start();
}

DeviceWatcher::~DeviceWatcher()
{
    if (m_lsblk) {
        m_lsblk->disconnect(this);
        m_lsblk->kill();
        m_lsblk->waitForFinished(500);
    }
    if (m_mountFd >= 0)
        ::close(m_mountFd);
}

void DeviceWatcher::setExtraMounts(const QStringList &folders, bool onlyExtra)
{
    m_extra = folders;
    m_onlyExtra = onlyExtra;
}

QString DeviceWatcher::unescape(const QString &field)
{
    // mountinfo writes spaces and the like as octal escapes: \040.
    QByteArray out;
    const QByteArray in = field.toUtf8();
    for (int i = 0; i < in.size(); ++i) {
        if (in[i] == '\\' && i + 3 < in.size()) {
            bool ok = false;
            const int value = in.mid(i + 1, 3).toInt(&ok, 8);
            if (ok) {
                out.append(static_cast<char>(value));
                i += 3;
                continue;
            }
        }
        out.append(in[i]);
    }
    return QString::fromUtf8(out);
}

QVector<IpodMount> DeviceWatcher::parseMountinfo(const QByteArray &mountinfo)
{
    QVector<IpodMount> out;
    for (const QByteArray &line : mountinfo.split('\n')) {
        const QList<QByteArray> fields = line.split(' ');
        const int dash = fields.indexOf("-");
        if (dash < 5 || dash + 2 >= fields.size())
            continue;
        const QString fsType = QString::fromUtf8(fields[dash + 1]);
        if (!ipodFileSystems.contains(fsType))
            continue;
        IpodMount ipod;
        ipod.mountpoint = unescape(QString::fromUtf8(fields[4]));
        ipod.device = unescape(QString::fromUtf8(fields[dash + 2]));
        const QStringList options = QString::fromUtf8(fields[5]).split(',');
        ipod.writable = options.contains("rw");
        out.append(ipod);
    }
    return out;
}

// The same id omapod-folio gives an iPod, so they share its backups.
QString DeviceWatcher::ipodId(const QString &mountpoint)
{
    QHash<QString, QString> info;
    QFile file(mountpoint + "/iPod_Control/Device/SysInfo");
    if (file.open(QIODevice::ReadOnly)) {
        for (const QByteArray &line : file.readAll().split('\n')) {
            const int colon = line.indexOf(':');
            if (colon < 0)
                continue;
            const QString value = QString::fromUtf8(line.mid(colon + 1)).trimmed();
            if (!value.isEmpty())
                info.insert(QString::fromUtf8(line.left(colon)).trimmed(), value);
        }
    }
    QString serial = info.value("pszSerialNumber");
    if (serial.isEmpty())
        serial = info.value("FirewireGuid");
    if (serial.isEmpty())
        serial = "mount-" + QCryptographicHash::hash(mountpoint.toUtf8(), QCryptographicHash::Sha1).toHex().left(12);
    static const QRegularExpression unsafe("[^A-Za-z0-9_-]");
    serial.remove(unsafe);
    return serial.isEmpty() ? QStringLiteral("ipod") : serial;
}

int DeviceWatcher::usbProduct(const QString &device, const QString &sysfs)
{
    // /dev/disk/by-id/… names are links to the real node.
    const QString resolved = QFileInfo(device).canonicalFilePath();
    const QString name = QFileInfo(resolved.isEmpty() ? device : resolved).fileName();
    if (name.isEmpty())
        return 0;
    // The block device sits under the USB device it's on; walk up to it.
    QDir dir(QFileInfo(sysfs + "/class/block/" + name).canonicalFilePath());
    const QString root = QFileInfo(sysfs).canonicalFilePath();
    while (!dir.path().isEmpty() && dir.path() != root && dir.path() != "/") {
        QFile vendor(dir.filePath("idVendor")), product(dir.filePath("idProduct"));
        if (vendor.open(QIODevice::ReadOnly) && product.open(QIODevice::ReadOnly)) {
            if (vendor.readAll().trimmed() != "05ac")
                return 0;
            bool ok = false;
            const int id = product.readAll().trimmed().toInt(&ok, 16);
            return ok ? id : 0;
        }
        if (!dir.cdUp())
            break;
    }
    return 0;
}

QVector<DeviceWatcher::BlockDevice> DeviceWatcher::parseBlockDevices(const QByteArray &json)
{
    const QJsonArray devices = QJsonDocument::fromJson(json).object().value("blockdevices").toArray();
    QHash<QString, QString> diskModel;
    for (const QJsonValue &value : devices) {
        const QJsonObject device = value.toObject();
        if (device.value("type").toString() == "disk")
            diskModel.insert(device.value("path").toString().section('/', -1),
                             device.value("vendor").toString().trimmed() + " " + device.value("model").toString());
    }
    QVector<BlockDevice> out;
    for (const QJsonValue &value : devices) {
        const QJsonObject device = value.toObject();
        const QString type = device.value("type").toString();
        const QString path = device.value("path").toString();
        const QString disk = type == "part" ? device.value("pkname").toString() : type == "disk" ? path.section('/', -1) : QString();
        if (disk.isEmpty() || !diskModel.value(disk).contains("iPod", Qt::CaseInsensitive))
            continue;
        if (!ipodFileSystems.contains(device.value("fstype").toString()))
            continue;
        out.append({path, device.value("label").toString(), device.value("mountpoint").isString()});
    }
    return out;
}

void DeviceWatcher::rescan()
{
    QVector<IpodMount> found;
    if (!m_onlyExtra) {
        QFile file("/proc/self/mountinfo");
        if (file.open(QIODevice::ReadOnly)) {
            for (IpodMount ipod : parseMountinfo(file.readAll())) {
                if (!isIpodFolder(ipod.mountpoint))
                    continue;
                ipod.label = QFileInfo(ipod.mountpoint).fileName();
                found.append(ipod);
            }
        }
    }
    for (const QString &folder : std::as_const(m_extra)) {
        if (!isIpodFolder(folder))
            continue;
        IpodMount ipod;
        ipod.mountpoint = QFileInfo(folder).absoluteFilePath();
        ipod.label = QFileInfo(folder).fileName();
        found.append(ipod);
    }
    for (IpodMount &ipod : found) {
        ipod.id = ipodId(ipod.mountpoint);
        ipod.writable = ipod.writable && QFileInfo(ipod.mountpoint + "/iPod_Control/iTunes").isWritable();
        if (ipod.device.startsWith("/dev/"))
            ipod.usbProduct = usbProduct(ipod.device);
    }
    if (found != m_ipods) {
        m_ipods = found;
        emit changed();
    }
    if (!m_onlyExtra)
        scanBlockDevices();
}

void DeviceWatcher::scanBlockDevices()
{
    if (m_lsblk) {
        m_lsblkAgain = true;
        return;
    }
    if (QStandardPaths::findExecutable("lsblk").isEmpty())
        return;
    m_lsblk = new QProcess(this);
    connect(m_lsblk, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const QByteArray json = m_lsblk->readAllStandardOutput();
        m_lsblk->deleteLater();
        m_lsblk = nullptr;
        if (code == 0 && status == QProcess::NormalExit)
            blockDevicesScanned(json);
        if (m_lsblkAgain) {
            m_lsblkAgain = false;
            scanBlockDevices();
        }
    });
    m_lsblk->start("lsblk", {"-J", "-l", "-o", "PATH,PKNAME,TYPE,FSTYPE,LABEL,MOUNTPOINT,MODEL,VENDOR"});
}

void DeviceWatcher::blockDevicesScanned(const QByteArray &json)
{
    QSet<QString> present;
    QString toMount, label;
    for (const BlockDevice &device : parseBlockDevices(json)) {
        present.insert(device.path);
        if (device.mounted || m_tried.contains(device.path) || m_held.contains(device.path) || !toMount.isEmpty())
            continue;
        toMount = device.path;
        label = device.label;
    }
    // Unplugged ones are forgotten, so plugging them in again mounts them.
    m_tried.intersect(present);
    m_held.intersect(present);
    m_present = present;

    if (toMount.isEmpty() || !m_mounting.isEmpty())
        return;
    if (QStandardPaths::findExecutable("udisksctl").isEmpty()) {
        emit problem(tr("An iPod is plugged in, but it can't be mounted without udisks2."));
        m_tried.insert(toMount);
        return;
    }
    m_tried.insert(toMount);
    m_mounting = label.isEmpty() ? QStringLiteral("iPod") : label;
    emit mountingChanged(m_mounting);
    auto *mount = new QProcess(this);
    connect(mount, &QProcess::finished, this, [this, mount](int code, QProcess::ExitStatus) {
        const QString error = QString::fromUtf8(mount->readAllStandardError()).trimmed();
        mount->deleteLater();
        m_mounting.clear();
        emit mountingChanged(QString());
        if (code != 0)
            emit problem(tr("Couldn't mount the iPod: %1").arg(error.section('\n', -1)));
        rescan();
    });
    mount->start("udisksctl", {"mount", "--no-user-interaction", "-b", toMount});
}

void DeviceWatcher::holdUnmounted(const QString &device)
{
    m_held.insert(device);
    const QString resolved = QFileInfo(device).canonicalFilePath();
    if (!resolved.isEmpty())
        m_held.insert(resolved);
}

void DeviceWatcher::eject(const IpodMount &ipod)
{
    // A folder standing in for an iPod has nothing to unmount.
    if (!ipod.device.startsWith("/dev/")) {
        emit ejected(ipod.mountpoint, QString());
        return;
    }
    // Ejected means it stays unmounted until it's plugged in again. Without
    // this, an iPod something else had mounted (udiskie, a file manager)
    // looked new to the next scan once unmounted, and was mounted straight
    // back, so it took a second Eject to see it go.
    holdUnmounted(ipod.device);
    auto *unmount = new QProcess(this);
    connect(unmount, &QProcess::finished, this, [this, unmount, ipod](int code, QProcess::ExitStatus) {
        const QString error = QString::fromUtf8(unmount->readAllStandardError()).trimmed();
        unmount->deleteLater();
        if (code != 0) {
            // Still mounted; it's this iPod's again.
            m_held.remove(ipod.device);
            emit ejected(ipod.mountpoint, error.section('\n', -1).isEmpty() ? tr("It's busy") : error.section('\n', -1));
            rescan();
            return;
        }
        // Powered down so its screen says it's OK to disconnect. Some iPods
        // won't; unmounted is safe enough either way.
        QProcess lsblk;
        lsblk.start("lsblk", {"-n", "-o", "PKNAME", ipod.device});
        lsblk.waitForFinished(2000);
        // A shuffle's file system is the whole disk, which has no parent.
        const QString parent = QString::fromUtf8(lsblk.readAllStandardOutput()).trimmed();
        const QString disk = parent.isEmpty() ? ipod.device : "/dev/" + parent;
        QProcess::startDetached("udisksctl", {"power-off", "--no-user-interaction", "-b", disk});
        emit ejected(ipod.mountpoint, QString());
        rescan();
    });
    unmount->start("udisksctl", {"unmount", "--no-user-interaction", "-b", ipod.device});
}
