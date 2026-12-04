#pragma once

#include <QColor>
#include <QDBusVariant>
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTimer>

// Follows the Omarchy theme live: its palette from colors.toml (light themes
// included), and Hyprland's window rounding as `radius`. The surfaces the
// window draws with are mixed from the theme's background and foreground the
// way Omarchy's shell mixes its panels, so every theme looks like itself.
// Text follows the desktop's size, as `textScale`.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(QColor foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QColor muted READ muted NOTIFY changed)
    Q_PROPERTY(QColor urgent READ urgent NOTIFY changed)
    Q_PROPERTY(QColor dim READ dim NOTIFY changed)
    Q_PROPERTY(QColor faint READ faint NOTIFY changed)
    Q_PROPERTY(QColor surface READ surface NOTIFY changed)
    Q_PROPERTY(QColor raised READ raised NOTIFY changed)
    Q_PROPERTY(QColor line READ line NOTIFY changed)
    Q_PROPERTY(QColor selected READ selected NOTIFY changed)
    Q_PROPERTY(QStringList swatches READ swatches NOTIFY changed)
    Q_PROPERTY(bool dark READ dark NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    Q_PROPERTY(QString fontFamily READ fontFamily CONSTANT)
    Q_PROPERTY(double textScale READ textScale NOTIFY textScaleChanged)

public:
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprctl = {});
    ~Theme() override;

    QColor accent() const { return color("accent", "#FFD60A"); }
    QColor accentForeground() const;
    QColor background() const { return color("background", "#101315"); }
    QColor foreground() const { return color("foreground", "#cacccc"); }
    QColor muted() const { return color("muted", mix(foreground(), background(), 0.55).name()); }
    QColor urgent() const { return color("red", "#a55555"); }
    QColor dim() const { return mix(foreground(), background(), 0.36); }
    QColor faint() const { return mix(foreground(), background(), 0.62); }
    QColor surface() const { return mix(background(), foreground(), dark() ? 0.055 : 0.045); }
    QColor raised() const { return mix(background(), foreground(), dark() ? 0.10 : 0.08); }
    QColor line() const { return mix(background(), foreground(), dark() ? 0.14 : 0.12); }
    QColor selected() const { return mix(background(), accent(), dark() ? 0.22 : 0.16); }
    QStringList swatches() const;
    bool dark() const;
    int radius() const { return m_radius; }
    QString fontFamily() const { return QStringLiteral("monospace"); }
    double textScale() const { return m_textScale; }

    Q_INVOKABLE static QColor mix(const QColor &a, const QColor &b, double amount);
    Q_INVOKABLE static QColor alpha(const QColor &color, double alpha);

    // Every "key = #rrggbb" in a colors.toml, plus its mode.
    static QHash<QString, QString> readColors(const QString &path);
    // How much larger than the default the desktop's text is: GNOME's
    // text-scaling-factor (what `omarchy display text size` sets) times its
    // interface font's size ("Adwaita Sans 11") over the default 11 points.
    static double textScaleFor(double scalingFactor, const QString &fontName);

signals:
    void changed();
    void textScaleChanged();

private slots:
    void portalSettingChanged(const QString &group, const QString &key, const QDBusVariant &value);

private:
    void readTextSetting(const QString &key, bool readOne = true);
    void applyTextSetting(const QString &key, const QVariant &value);

    QColor color(const char *key, const char *fallback) const;
    QColor color(const char *key, const QString &fallback) const;
    void reload();
    void refreshRounding();

    QString m_directory;
    QHash<QString, QString> m_colors;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    QProcess m_roundingProcess;
    QTimer m_roundingPoll, m_roundingTimeout;
    double m_scalingFactor = 1.0;
    QString m_fontName;
    double m_textScale = 1.0;
};
