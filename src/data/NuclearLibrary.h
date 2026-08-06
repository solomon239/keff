#pragma once

#include <QMap>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

namespace keff {

struct LibraryStatus {
    bool loaded = false;
    QString path;
    QString message;
    int neutronNuclides = 0;
    int photonElements = 0;
    int thermalTables = 0;
};

class NuclearLibrary : public QObject {
    Q_OBJECT
public:
    static NuclearLibrary& instance();

    bool load(const QString& location);
    void autoDetect();
    const LibraryStatus& status() const { return status_; }

    bool hasNuclide(const QString& name) const { return neutron_.contains(name); }
    bool hasPhotonElement(const QString& symbol) const { return photon_.contains(symbol); }
    QStringList nuclides() const { return neutron_.values(); }
    QStringList thermalTables() const { return thermal_; }
    QStringList thermalTablesFor(const QString& symbol) const;
    QString neutronPath(const QString& name) const { return neutronPaths_.value(name); }
    QString photonPath(const QString& symbol) const { return photonPaths_.value(symbol); }
    QString thermalPath(const QString& name) const { return thermalPaths_.value(name); }
    QString crossSectionsFile() const { return status_.path; }

    static QString resolveCrossSectionsFile(const QString& location);

signals:
    void changed();

private:
    NuclearLibrary() = default;

    LibraryStatus status_;
    QSet<QString> neutron_;
    QSet<QString> photon_;
    QMap<QString, QString> photonPaths_;
    QStringList thermal_;
    QMap<QString, QString> neutronPaths_;
    QMap<QString, QString> thermalPaths_;
};

}
