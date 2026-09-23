#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace keff {

enum class FileState { Ok, Missing, GitLfsPointer, NotHdf5, TooSmall, Unreadable };

struct LibraryEntry {
    QString type;
    QStringList names;
    QString relativePath;
    QString absolutePath;
    qint64 bytes = 0;
    FileState state = FileState::Ok;
};

struct LibraryReport {
    bool indexFound = false;
    bool indexValid = false;
    QString indexPath;
    QString directory;
    QString error;
    QVector<LibraryEntry> entries;
    int count(const QString& type) const;
    int count(const QString& type, FileState state) const;
    int broken() const;
    int usable(const QString& type) const;
    qint64 totalBytes() const;
    QStringList namesWith(const QString& type, FileState state) const;
    QString verdict() const;
    bool usableForNeutrons() const { return usable(QStringLiteral("neutron")) > 0; }
};

namespace librarycheck {

LibraryReport scan(const QString& location);
QString stateText(FileState state);
QString stateExplanation(FileState state);
QStringList temperatures(const QString& hdf5Path, const QString& group);
QStringList thermalNuclides(const QString& hdf5Path);
FileState inspectFile(const QString& path, qint64* bytes);

}

}
