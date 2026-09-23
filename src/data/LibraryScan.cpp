#include "data/LibraryScan.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QXmlStreamReader>
#include <algorithm>
#include <hdf5.h>

#include "data/NuclearLibrary.h"

namespace keff {

int LibraryReport::count(const QString& type) const {
    int n = 0;
    for (const LibraryEntry& e : entries)
        if (e.type == type) n += std::max<qsizetype>(1, e.names.size());
    return n;
}

int LibraryReport::count(const QString& type, FileState state) const {
    int n = 0;
    for (const LibraryEntry& e : entries)
        if (e.type == type && e.state == state) n += std::max<qsizetype>(1, e.names.size());
    return n;
}

int LibraryReport::broken() const {
    int n = 0;
    for (const LibraryEntry& e : entries)
        if (e.state != FileState::Ok) n += std::max<qsizetype>(1, e.names.size());
    return n;
}

int LibraryReport::usable(const QString& type) const { return count(type, FileState::Ok); }

qint64 LibraryReport::totalBytes() const {
    qint64 sum = 0;
    for (const LibraryEntry& e : entries) sum += e.bytes;
    return sum;
}

QStringList LibraryReport::namesWith(const QString& type, FileState state) const {
    QStringList list;
    for (const LibraryEntry& e : entries)
        if (e.type == type && e.state == state) list << e.names;
    list.sort();
    return list;
}

QString LibraryReport::verdict() const {
    if (!indexFound) return QStringLiteral("No cross_sections.xml was found in the selected location.");
    if (!indexValid) return error.isEmpty() ? QStringLiteral("The index file is not a valid OpenMC cross_sections.xml.") : error;
    if (entries.isEmpty()) return QStringLiteral("The index lists no data files.");
    const int lfs = count(QStringLiteral("neutron"), FileState::GitLfsPointer) + count(QStringLiteral("thermal"), FileState::GitLfsPointer) + count(QStringLiteral("photon"), FileState::GitLfsPointer);
    const int missing = count(QStringLiteral("neutron"), FileState::Missing) + count(QStringLiteral("thermal"), FileState::Missing) + count(QStringLiteral("photon"), FileState::Missing);
    if (!usableForNeutrons()) {
        if (lfs > 0) return QStringLiteral("None of the neutron files can be read. %1 file(s) are Git LFS placeholders (a few bytes of text instead of data); retrieve the data files with Git LFS.").arg(lfs);
        if (missing > 0) return QStringLiteral("None of the neutron files listed in the index exist in this folder.");
        return QStringLiteral("None of the neutron files can be read.");
    }
    if (broken() == 0) return QStringLiteral("The library is complete: every file listed in the index is present and has the HDF5 signature.");
    return QStringLiteral("%1 of %2 listed entries are unusable (%3 missing, %4 Git LFS placeholders).")
        .arg(broken())
        .arg(count(QStringLiteral("neutron")) + count(QStringLiteral("thermal")) + count(QStringLiteral("photon")))
        .arg(missing)
        .arg(lfs);
}

namespace librarycheck {

FileState inspectFile(const QString& path, qint64* bytes) {
    QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        if (bytes) *bytes = 0;
        return FileState::Missing;
    }
    if (bytes) *bytes = info.size();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return FileState::Unreadable;
    const QByteArray head = file.read(256);
    if (head.startsWith("version https://git-lfs.github.com/spec")) return FileState::GitLfsPointer;
    if (info.size() < 512) return FileState::TooSmall;
    static const char signature[8] = {char(0x89), 'H', 'D', 'F', '\r', '\n', 0x1a, '\n'};
    if (head.size() >= 8 && std::equal(signature, signature + 8, head.constData())) return FileState::Ok;
    QFile probe(path);
    if (probe.open(QIODevice::ReadOnly)) {
        for (qint64 offset = 512; offset <= 65536 && offset + 8 <= info.size(); offset *= 2) {
            probe.seek(offset);
            const QByteArray block = probe.read(8);
            if (block.size() == 8 && std::equal(signature, signature + 8, block.constData())) return FileState::Ok;
        }
    }
    return FileState::NotHdf5;
}

QString stateText(FileState state) {
    switch (state) {
    case FileState::Ok: return QStringLiteral("OK");
    case FileState::Missing: return QStringLiteral("Missing");
    case FileState::GitLfsPointer: return QStringLiteral("Git LFS placeholder");
    case FileState::NotHdf5: return QStringLiteral("Not an HDF5 file");
    case FileState::TooSmall: return QStringLiteral("Too small");
    case FileState::Unreadable: return QStringLiteral("Unreadable");
    }
    return {};
}

QString stateExplanation(FileState state) {
    switch (state) {
    case FileState::Ok: return QStringLiteral("The file exists and starts with the HDF5 signature.");
    case FileState::Missing: return QStringLiteral("The index lists this file but it is not in the folder.");
    case FileState::GitLfsPointer: return QStringLiteral("The file is a Git LFS pointer (a short text file), not nuclear data. Retrieve the data file with Git LFS or download the library archive.");
    case FileState::NotHdf5: return QStringLiteral("The file does not start with the HDF5 signature. It may be truncated or in another format.");
    case FileState::TooSmall: return QStringLiteral("The file is too small to hold nuclear data.");
    case FileState::Unreadable: return QStringLiteral("The file exists but cannot be opened. Check the permissions.");
    }
    return {};
}

LibraryReport scan(const QString& location) {
    LibraryReport report;
    const QString file = NuclearLibrary::resolveCrossSectionsFile(location);
    if (file.isEmpty()) return report;
    report.indexFound = true;
    report.indexPath = file;
    QFile handle(file);
    if (!handle.open(QIODevice::ReadOnly)) {
        report.error = QStringLiteral("The index file cannot be opened.");
        return report;
    }
    const QDir base = QFileInfo(file).absoluteDir();
    report.directory = base.absolutePath();
    QString root;
    QXmlStreamReader xml(&handle);
    bool sawRoot = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement()) continue;
        if (xml.name() == QLatin1String("cross_sections")) sawRoot = true;
        if (xml.name() == QLatin1String("directory")) {
            root = xml.readElementText().trimmed();
            continue;
        }
        if (xml.name() != QLatin1String("library")) continue;
        LibraryEntry entry;
        const auto attrs = xml.attributes();
        entry.type = attrs.value("type").toString();
        entry.names = attrs.value("materials").toString().split(' ', Qt::SkipEmptyParts);
        entry.relativePath = attrs.value("path").toString();
        const QString prefix = root.isEmpty() ? base.absolutePath() : (QDir::isAbsolutePath(root) ? root : base.filePath(root));
        entry.absolutePath = QDir::isAbsolutePath(entry.relativePath) ? entry.relativePath : QDir(prefix).filePath(entry.relativePath);
        entry.state = inspectFile(entry.absolutePath, &entry.bytes);
        report.entries.append(entry);
    }
    if (xml.hasError() || !sawRoot) {
        report.error = QStringLiteral("The index file is not valid XML: %1").arg(xml.errorString());
        report.entries.clear();
        return report;
    }
    report.indexValid = true;
    return report;
}

namespace {

struct Collector {
    QStringList names;
};

herr_t collect(hid_t, const char* name, const H5L_info_t*, void* data) {
    static_cast<Collector*>(data)->names << QString::fromUtf8(name);
    return 0;
}

}

QStringList temperatures(const QString& hdf5Path, const QString& group) {
    H5Eset_auto2(H5E_DEFAULT, nullptr, nullptr);
    const hid_t file = H5Fopen(hdf5Path.toUtf8().constData(), H5F_ACC_RDONLY, H5P_DEFAULT);
    if (file < 0) return {};
    Collector c;
    const QString path = group + QStringLiteral("/kTs");
    const hid_t g = H5Gopen2(file, path.toUtf8().constData(), H5P_DEFAULT);
    if (g >= 0) {
        hsize_t idx = 0;
        H5Literate(g, H5_INDEX_NAME, H5_ITER_INC, &idx, collect, &c);
        H5Gclose(g);
    }
    H5Fclose(file);
    std::sort(c.names.begin(), c.names.end(), [](const QString& a, const QString& b) { return a.chopped(1).toDouble() < b.chopped(1).toDouble(); });
    return c.names;
}

QStringList thermalNuclides(const QString& hdf5Path) {
    H5Eset_auto2(H5E_DEFAULT, nullptr, nullptr);
    const hid_t file = H5Fopen(hdf5Path.toUtf8().constData(), H5F_ACC_RDONLY, H5P_DEFAULT);
    if (file < 0) return {};
    QStringList result;
    Collector c;
    hsize_t idx = 0;
    H5Literate(file, H5_INDEX_NAME, H5_ITER_INC, &idx, collect, &c);
    for (const QString& group : c.names) {
        const hid_t g = H5Gopen2(file, group.toUtf8().constData(), H5P_DEFAULT);
        if (g < 0) continue;
        const hid_t a = H5Aopen(g, "nuclides", H5P_DEFAULT);
        if (a >= 0) {
            const hid_t type = H5Aget_type(a);
            const hid_t space = H5Aget_space(a);
            const hssize_t n = H5Sget_simple_extent_npoints(space);
            if (H5Tis_variable_str(type) > 0) {
                std::vector<char*> raw(static_cast<std::size_t>(n), nullptr);
                const hid_t mem = H5Tcopy(H5T_C_S1);
                H5Tset_size(mem, H5T_VARIABLE);
                if (H5Aread(a, mem, raw.data()) >= 0)
                    for (char* s : raw)
                        if (s) result << QString::fromUtf8(s);
                H5Dvlen_reclaim(mem, space, H5P_DEFAULT, raw.data());
                H5Tclose(mem);
            } else {
                const std::size_t size = H5Tget_size(type);
                std::vector<char> buffer(size * static_cast<std::size_t>(n) + 1, 0);
                if (H5Aread(a, type, buffer.data()) >= 0)
                    for (hssize_t i = 0; i < n; ++i) result << QString::fromUtf8(buffer.data() + size * static_cast<std::size_t>(i), static_cast<qsizetype>(size)).remove(QChar(0)).trimmed();
            }
            H5Sclose(space);
            H5Tclose(type);
            H5Aclose(a);
        }
        H5Gclose(g);
    }
    H5Fclose(file);
    result.removeDuplicates();
    return result;
}

}

}
