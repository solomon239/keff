#include "data/NuclearLibrary.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QXmlStreamReader>
#include <algorithm>

namespace keff {

NuclearLibrary& NuclearLibrary::instance() {
    static NuclearLibrary library;
    return library;
}

QString NuclearLibrary::resolveCrossSectionsFile(const QString& location) {
    if (location.isEmpty()) return {};
    const QFileInfo info(location);
    if (info.isFile()) return info.absoluteFilePath();
    const QDir dir(location);
    if (dir.exists(QStringLiteral("cross_sections.xml"))) return dir.filePath(QStringLiteral("cross_sections.xml"));
    for (const QFileInfo& sub : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QDir child(sub.absoluteFilePath());
        if (child.exists(QStringLiteral("cross_sections.xml"))) return child.filePath(QStringLiteral("cross_sections.xml"));
    }
    return {};
}

bool NuclearLibrary::load(const QString& location) {
    status_ = {};
    neutron_.clear();
    photon_.clear();
    photonPaths_.clear();
    thermal_.clear();
    neutronPaths_.clear();
    thermalPaths_.clear();

    const QString file = resolveCrossSectionsFile(location);
    if (file.isEmpty()) {
        status_.message = QStringLiteral("No cross_sections.xml was found in the selected location.");
        emit changed();
        return false;
    }
    QFile handle(file);
    if (!handle.open(QIODevice::ReadOnly)) {
        status_.message = QStringLiteral("The nuclear data index could not be opened.");
        emit changed();
        return false;
    }
    const QDir base = QFileInfo(file).absoluteDir();
    QString root;
    QXmlStreamReader xml(&handle);
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement()) continue;
        if (xml.name() == QLatin1String("directory")) {
            root = xml.readElementText().trimmed();
            continue;
        }
        if (xml.name() != QLatin1String("library")) continue;
        const auto attrs = xml.attributes();
        const QString type = attrs.value("type").toString();
        const QString material = attrs.value("materials").toString();
        const QString rel = attrs.value("path").toString();
        const QString dirPrefix = root.isEmpty() ? base.absolutePath() : (QDir::isAbsolutePath(root) ? root : base.filePath(root));
        const QString absolute = QDir::isAbsolutePath(rel) ? rel : QDir(dirPrefix).filePath(rel);
        for (const QString& name : material.split(' ', Qt::SkipEmptyParts)) {
            if (type == QLatin1String("neutron")) {
                neutron_.insert(name);
                neutronPaths_.insert(name, absolute);
            } else if (type == QLatin1String("photon")) {
                photon_.insert(name);
                photonPaths_.insert(name, absolute);
            } else if (type == QLatin1String("thermal")) {
                thermal_.append(name);
                thermalPaths_.insert(name, absolute);
            }
        }
    }
    if (xml.hasError() || neutron_.isEmpty()) {
        status_.message = QStringLiteral("The nuclear data index is not valid or lists no neutron data.");
        neutron_.clear();
        emit changed();
        return false;
    }
    std::sort(thermal_.begin(), thermal_.end());
    status_.loaded = true;
    status_.path = file;
    status_.neutronNuclides = neutron_.size();
    status_.photonElements = photon_.size();
    status_.thermalTables = thermal_.size();
    status_.message = QStringLiteral("Nuclear data library loaded.");
    emit changed();
    return true;
}

void NuclearLibrary::autoDetect() {
    QSettings settings;
    QStringList candidates;
    candidates << settings.value(QStringLiteral("data/path")).toString();
    candidates << qEnvironmentVariable("OPENMC_CROSS_SECTIONS");
    const QString app = QCoreApplication::applicationDirPath();
    candidates << app + QStringLiteral("/data") << app + QStringLiteral("/../data");
#ifdef Q_OS_MACOS
    candidates << app + QStringLiteral("/../Resources/data");
#endif
    for (const QString& candidate : candidates) {
        if (candidate.isEmpty()) continue;
        if (load(candidate)) {
            settings.setValue(QStringLiteral("data/path"), candidate);
            return;
        }
    }
    status_ = {};
    status_.message = QStringLiteral("No nuclear data library is configured. Select a library in Settings.");
    emit changed();
}

QStringList NuclearLibrary::thermalTablesFor(const QString& symbol) const {
    QStringList matches;
    if (symbol.isEmpty()) return matches;
    static const QRegularExpression inPattern(QStringLiteral("^c_([A-Za-z]+)\\d*_in_"));
    static const QRegularExpression specialPattern(QStringLiteral("^c_(para|ortho)_([A-Za-z]+)$"));
    const QString lower = symbol.toLower();
    for (const QString& table : thermal_) {
        const auto in = inPattern.match(table);
        if (in.hasMatch() && in.captured(1).toLower() == lower) {
            matches.append(table);
            continue;
        }
        const auto special = specialPattern.match(table);
        if (special.hasMatch() && special.captured(2).toLower() == lower) {
            matches.append(table);
            continue;
        }
        if (lower == QLatin1String("c") && table.toLower().contains(QStringLiteral("graphite"))) matches.append(table);
    }
    return matches;
}

}
