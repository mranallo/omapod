// Theme watching follows Omacut (MIT, David Heinemeier Hansson).
#include "theme.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <cmath>

namespace {
const QString portalService = QStringLiteral("org.freedesktop.portal.Desktop");
const QString portalPath = QStringLiteral("/org/freedesktop/portal/desktop");
const QString portalSettings = QStringLiteral("org.freedesktop.portal.Settings");
const QString interfaceGroup = QStringLiteral("org.gnome.desktop.interface");

// The portal wraps values in variants, older ones twice.
QVariant unwrap(QVariant value)
{
    while (value.metaType() == QMetaType::fromType<QDBusVariant>())
        value = value.value<QDBusVariant>().variant();
    return value;
}
}

Theme::Theme(const QString &directory, QObject *parent, const QString &hyprctl)
    : QObject(parent),
      m_directory(directory.isEmpty() ? QDir::homePath() + "/.local/state/omarchy/current" : directory)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);

    // Corners follow Hyprland's effective rounding, which themes and personal
    // overrides can both set, so ask hyprctl rather than reading its config.
    // Without Hyprland the corners stay sharp, like Omarchy's default.
    m_hyprctl = !hyprctl.isEmpty() ? hyprctl
                : directory.isEmpty() && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")
                    ? QStandardPaths::findExecutable("hyprctl")
                    : QString();
    m_roundingTimeout.setSingleShot(true);
    m_roundingTimeout.setInterval(500);
    connect(&m_roundingTimeout, &QTimer::timeout, &m_roundingProcess, &QProcess::kill);
    connect(&m_roundingProcess, &QProcess::errorOccurred, this, [this] { m_roundingTimeout.stop(); });
    connect(&m_roundingProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_roundingTimeout.stop();
        const auto value = QJsonDocument::fromJson(m_roundingProcess.readAllStandardOutput()).object().value("int");
        if (code != 0 || status != QProcess::NormalExit || !value.isDouble() || value.toInt(-1) < 0)
            return;
        if (value.toInt() != m_radius) {
            m_radius = value.toInt();
            emit changed();
        }
    });
    m_roundingPoll.setInterval(1000);
    connect(&m_roundingPoll, &QTimer::timeout, this, &Theme::refreshRounding);
    if (!m_hyprctl.isEmpty())
        m_roundingPoll.start();
    reload();

    // The desktop's text size, from the settings portal, which says when it
    // changes. Tests (which name a folder) keep the default size.
    if (directory.isEmpty()) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.connect(portalService, portalPath, portalSettings, QStringLiteral("SettingChanged"), this,
                    SLOT(portalSettingChanged(QString, QString, QDBusVariant)));
        readTextSetting(QStringLiteral("text-scaling-factor"));
        readTextSetting(QStringLiteral("font-name"));
    }
}

Theme::~Theme()
{
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingProcess.kill();
        m_roundingProcess.waitForFinished(1000);
    }
}

void Theme::refreshRounding()
{
    if (m_hyprctl.isEmpty() || m_roundingProcess.state() != QProcess::NotRunning)
        return;
    m_roundingProcess.start(m_hyprctl, {"-j", "getoption", "decoration:rounding"});
    m_roundingTimeout.start();
}

QHash<QString, QString> Theme::readColors(const QString &path)
{
    QHash<QString, QString> colors;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return colors;
    static const QRegularExpression entry(R"re(^\s*([A-Za-z0-9_]+)\s*=\s*["']?(#[0-9a-fA-F]{6}|dark|light)\b)re",
                                          QRegularExpression::MultilineOption);
    auto it = entry.globalMatch(QString::fromUtf8(file.readAll()));
    while (it.hasNext()) {
        const auto match = it.next();
        colors.insert(match.captured(1).toLower(), match.captured(2));
    }
    return colors;
}

QColor Theme::color(const char *key, const char *fallback) const
{
    return color(key, QString::fromLatin1(fallback));
}

QColor Theme::color(const char *key, const QString &fallback) const
{
    const QString value = m_colors.value(QLatin1String(key));
    return QColor(value.startsWith('#') ? value : fallback);
}

QColor Theme::mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(static_cast<float>(a.redF() + (b.redF() - a.redF()) * t),
                            static_cast<float>(a.greenF() + (b.greenF() - a.greenF()) * t),
                            static_cast<float>(a.blueF() + (b.blueF() - a.blueF()) * t),
                            static_cast<float>(a.alphaF() + (b.alphaF() - a.alphaF()) * t));
}

QColor Theme::alpha(const QColor &color, double alpha)
{
    QColor out = color;
    out.setAlphaF(static_cast<float>(qBound(0.0, alpha, 1.0)));
    return out;
}

namespace {
double luminance(const QColor &c)
{
    auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    return .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
}
}

bool Theme::dark() const
{
    const QString mode = m_colors.value("mode");
    if (mode == "light")
        return false;
    if (mode == "dark")
        return true;
    return luminance(background()) < 0.4;
}

// Black or white, whichever reads on the accent (WCAG relative luminance).
QColor Theme::accentForeground() const
{
    return luminance(accent()) > .179 ? QColor("black") : QColor("white");
}

// The theme's own hues, for album covers that don't have art.
QStringList Theme::swatches() const
{
    QStringList out;
    for (const char *name : {"red", "orange", "yellow", "green", "cyan", "blue", "magenta"}) {
        const QString value = m_colors.value(QLatin1String(name));
        if (value.startsWith('#'))
            out.append(value);
    }
    if (out.isEmpty()) {
        for (int i = 1; i <= 6; ++i) {
            const QString value = m_colors.value(QStringLiteral("color%1").arg(i));
            if (value.startsWith('#'))
                out.append(value);
        }
    }
    if (out.isEmpty())
        out << accent().name();
    return out;
}

void Theme::reload()
{
    refreshRounding();
    const auto paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);

    // A theme switch replaces symlinks and files, so watch the parents too and
    // re-arm after every change. Watching the nearest existing ancestor means
    // installing Omarchy later works without restarting the app.
    QString ancestor = m_directory;
    while (!QFileInfo::exists(ancestor) && ancestor != "/")
        ancestor = QFileInfo(ancestor).absolutePath();
    QStringList candidates{ancestor, QFileInfo(ancestor).absolutePath(), m_directory, m_directory + "/theme",
                           m_directory + "/theme/colors.toml"};
    candidates.removeDuplicates();
    for (const auto &path : candidates)
        if (QFileInfo::exists(path))
            m_watcher.addPath(path);

    const auto colors = readColors(m_directory + "/theme/colors.toml");
    if (colors != m_colors) {
        m_colors = colors;
        emit changed();
    }
}

double Theme::textScaleFor(double scalingFactor, const QString &fontName)
{
    if (!(scalingFactor > 0))
        scalingFactor = 1.0;
    bool ok = false;
    double points = fontName.section(QLatin1Char(' '), -1).toDouble(&ok);
    if (!ok || points <= 0)
        points = 11.0;
    return qBound(0.75, scalingFactor * points / 11.0, 2.5);
}

void Theme::readTextSetting(const QString &key, bool readOne)
{
    QDBusMessage message = QDBusMessage::createMethodCall(portalService, portalPath, portalSettings,
                                                          readOne ? QStringLiteral("ReadOne") : QStringLiteral("Read"));
    message << interfaceGroup << key;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 3000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, key, readOne](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        const QDBusPendingReply<QVariant> reply = *call;
        if (!reply.isError())
            applyTextSetting(key, unwrap(reply.argumentAt(0)));
        else if (readOne && reply.error().type() == QDBusError::UnknownMethod)
            readTextSetting(key, false);  // A portal from before ReadOne.
    });
}

void Theme::portalSettingChanged(const QString &group, const QString &key, const QDBusVariant &value)
{
    if (group == interfaceGroup)
        applyTextSetting(key, unwrap(value.variant()));
}

void Theme::applyTextSetting(const QString &key, const QVariant &value)
{
    if (key == QLatin1String("text-scaling-factor"))
        m_scalingFactor = value.toDouble();
    else if (key == QLatin1String("font-name"))
        m_fontName = value.toString();
    else
        return;
    const double scale = textScaleFor(m_scalingFactor, m_fontName);
    if (!qFuzzyCompare(scale, m_textScale)) {
        m_textScale = scale;
        emit textScaleChanged();
    }
}
