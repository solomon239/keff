#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

#include "data/LibraryScan.h"

using namespace keff;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-84s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

void write(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(data);
}

QByteArray hdf5Stub() {
    QByteArray b(2048, '\0');
    const char sig[8] = {char(0x89), 'H', 'D', 'F', '\r', '\n', 0x1a, '\n'};
    b.replace(0, 8, QByteArray(sig, 8));
    return b;
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    const QString root = dir.path();
    write(root + "/neutron/H1.h5", hdf5Stub());
    write(root + "/neutron/U235.h5", "version https://git-lfs.github.com/spec/v1\noid sha256:00\nsize 1\n");
    write(root + "/neutron/Fe56.h5", QByteArray(4096, 'x'));
    write(root + "/neutron/Tiny.h5", QByteArray(100, 'x'));
    write(root + "/photon/H.h5", hdf5Stub());
    write(root + "/cross_sections.xml",
          "<?xml version='1.0'?><cross_sections>"
          "<library materials=\"H1\" path=\"neutron/H1.h5\" type=\"neutron\"/>"
          "<library materials=\"U235\" path=\"neutron/U235.h5\" type=\"neutron\"/>"
          "<library materials=\"Fe56\" path=\"neutron/Fe56.h5\" type=\"neutron\"/>"
          "<library materials=\"Tiny\" path=\"neutron/Tiny.h5\" type=\"neutron\"/>"
          "<library materials=\"Pu239\" path=\"neutron/Pu239.h5\" type=\"neutron\"/>"
          "<library materials=\"H\" path=\"photon/H.h5\" type=\"photon\"/>"
          "<library materials=\"c_Foo\" path=\"neutron/c_Foo.h5\" type=\"thermal\"/>"
          "</cross_sections>");
    const LibraryReport r = librarycheck::scan(root);
    check(r.indexFound && r.indexValid, "a well-formed index is accepted");
    check(r.entries.size() == 7, "all seven entries are listed");
    check(r.count("neutron") == 5 && r.count("photon") == 1 && r.count("thermal") == 1, "entries are counted per type");
    check(r.count("neutron", FileState::Ok) == 1, "one neutron file is good");
    check(r.namesWith("neutron", FileState::GitLfsPointer) == QStringList{"U235"}, "the Git LFS placeholder is identified by name");
    check(r.namesWith("neutron", FileState::NotHdf5) == QStringList{"Fe56"}, "a large non-HDF5 file is flagged");
    check(r.namesWith("neutron", FileState::TooSmall) == QStringList{"Tiny"}, "a tiny file is flagged");
    check(r.namesWith("neutron", FileState::Missing) == QStringList{"Pu239"}, "a missing file is flagged");
    check(r.count("thermal", FileState::Missing) == 1, "a missing thermal table is flagged");
    check(r.count("photon", FileState::Ok) == 1, "a good photon file is accepted");
    check(r.broken() == 5, "five entries are unusable");
    check(r.usableForNeutrons() && r.verdict().contains("5 of 7"), "the verdict states how many entries are unusable");

    QTemporaryDir empty;
    check(!librarycheck::scan(empty.path()).indexFound && librarycheck::scan(empty.path()).verdict().contains("No cross_sections.xml"), "a folder without an index is reported");
    QTemporaryDir bad;
    write(bad.path() + "/cross_sections.xml", "<cross_sections><library");
    const LibraryReport br = librarycheck::scan(bad.path());
    check(br.indexFound && !br.indexValid && br.verdict().contains("not valid XML"), "a malformed index is reported with the parser error");
    QTemporaryDir allLfs;
    write(allLfs.path() + "/neutron/U235.h5", "version https://git-lfs.github.com/spec/v1\noid sha256:00\nsize 1\n");
    write(allLfs.path() + "/cross_sections.xml", "<cross_sections><library materials=\"U235\" path=\"neutron/U235.h5\" type=\"neutron\"/></cross_sections>");
    const LibraryReport lr = librarycheck::scan(allLfs.path());
    check(!lr.usableForNeutrons() && lr.verdict().contains("Git LFS"), "a library of placeholders says so and is not usable");

    const QString d71 = qEnvironmentVariable("KEFF_TEST_DATA");
    if (!d71.isEmpty()) {
        const LibraryReport real = librarycheck::scan(d71);
        std::printf("real library %s: %d neutron, %d thermal, %d photon entries, %d ok neutron, %d broken\n", d71.toUtf8().constData(), real.count("neutron"), real.count("thermal"),
                    real.count("photon"), real.count("neutron", FileState::Ok), real.broken());
        check(real.indexValid && real.usableForNeutrons(), "the ENDF/B-VII.1 test library has usable neutron files");
        check(real.count("neutron", FileState::GitLfsPointer) == 0, "no good file of the test library is a placeholder");
        QString h1;
        for (const LibraryEntry& e : real.entries)
            if (e.names.contains("H1") && e.type == "neutron") h1 = e.absolutePath;
        check(librarycheck::temperatures(h1, "H1") == QStringList{"294K"}, "H1 temperatures read from the HDF5 file are 294K");
        QString thermal;
        for (const LibraryEntry& e : real.entries)
            if (e.names.contains("c_H_in_H2O")) thermal = e.absolutePath;
        check(librarycheck::thermalNuclides(thermal) == QStringList{"H1"}, "c_H_in_H2O is listed as applying to H1");
        check(!librarycheck::temperatures(thermal, "c_H_in_H2O").isEmpty(), "thermal table temperatures are read");
    }
    const QString d80 = qEnvironmentVariable("KEFF_TEST_DATA80");
    if (!d80.isEmpty()) {
        const LibraryReport real = librarycheck::scan(d80);
        std::printf("v80: lfs placeholders = %d\n", real.count("neutron", FileState::GitLfsPointer));
        check(real.namesWith("neutron", FileState::GitLfsPointer).contains("U235"), "the ENDF/B-VIII.0 test folder's U235 file is recognised as an LFS placeholder");
    }
    std::printf(failures == 0 ? "INTERFACE LIBRARY PASSED\n" : "INTERFACE LIBRARY FAILED (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
