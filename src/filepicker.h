#pragma once

#include <QList>
#include <QObject>
#include <QUrl>

// Where music to add comes from. The portal one shows the desktop's own file
// chooser; tests hand in a fake.
class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    virtual ~FilePicker() = default;

    virtual void openMusic() = 0;
    virtual void openFolder() = 0;

signals:
    void picked(const QList<QUrl> &urls);
    void failed(const QString &message);
};
