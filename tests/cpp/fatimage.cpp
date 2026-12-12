/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (C) 2026 T3 Gemstone
 */

#include "fatimage.h"
#include <QtGlobal>
#include <cstring>

namespace {

constexpr int kSector = 512;
constexpr quint32 kPartStart = 2048;

void put16(QByteArray &b, int off, quint16 v) { for (int i = 0; i < 2; i++) b[off + i] = char(v >> (8 * i)); }
void put32(QByteArray &b, int off, quint32 v) { for (int i = 0; i < 4; i++) b[off + i] = char(v >> (8 * i)); }
void put64(QByteArray &b, int off, quint64 v) { for (int i = 0; i < 8; i++) b[off + i] = char(v >> (8 * i)); }

quint32 crc32(const QByteArray &d)
{
    quint32 c = 0xFFFFFFFFu;
    for (uchar ch : d) {
        c ^= ch;
        for (int k = 0; k < 8; k++)
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}

struct Geometry {
    quint32 totalSectors, secPerClus, fatSectors, rootEntries;
};

Geometry geometryFor(FatKind kind)
{
    // FAT12: 2 MiB, 1 sector/cluster -> 4039 clusters (< 4085)
    // FAT16: 8 MiB, 2 sectors/cluster -> 8143 clusters (>= 4085)
    if (kind == FatKind::Fat12)
        return {4096, 1, 12, 512};
    return {16384, 2, 32, 512};
}

}

QByteArray makeFatDisk(FatKind kind, const QList<FatFile> &files, const QByteArray &volumeLabel, bool gpt, int clustersPerFile)
{
    const Geometry g = geometryFor(kind);
    const quint32 reserved = 1, numFats = 2;
    const quint32 rootSectors = g.rootEntries * 32 / kSector;
    const quint32 dataStart = reserved + numFats * g.fatSectors + rootSectors;
    const quint32 clusterBytes = g.secPerClus * kSector;
    const quint32 clusters = (g.totalSectors - dataStart) / g.secPerClus;

    QByteArray part(int(g.totalSectors) * kSector, '\0');

    // BPB
    part[0] = char(0xEB); part[1] = char(0x3C); part[2] = char(0x90);
    memcpy(part.data() + 3, "MSDOS5.0", 8);
    put16(part, 11, kSector);
    part[13] = char(g.secPerClus);
    put16(part, 14, reserved);
    part[16] = char(numFats);
    put16(part, 17, g.rootEntries);
    put16(part, 19, g.totalSectors);
    part[21] = char(0xF8);
    put16(part, 22, g.fatSectors);
    put16(part, 24, 32);
    put16(part, 26, 64);
    put32(part, 28, kPartStart);
    part[36] = char(0x80);
    part[38] = char(0x29);
    put32(part, 39, 0x12345678);
    memcpy(part.data() + 43, "NO NAME    ", 11);
    memcpy(part.data() + 54, kind == FatKind::Fat12 ? "FAT12   " : "FAT16   ", 8);
    part[510] = char(0x55); part[511] = char(0xAA);

    // FAT
    QList<quint16> fat(int(clusters) + 2, 0);
    fat[0] = 0xFFF8;
    fat[1] = 0xFFFF;

    // Root directory
    const int rootOff = int((reserved + numFats * g.fatSectors) * kSector);
    int entry = 0;
    auto entryPtr = [&]() { return part.data() + rootOff + entry * 32; };
    if (!volumeLabel.isEmpty()) {
        QByteArray lab = volumeLabel.leftJustified(11, ' ', true);
        memcpy(entryPtr(), lab.constData(), 11);
        entryPtr()[11] = char(0x08);
        entry++;
    }

    quint32 nextCluster = 2;
    for (const FatFile &f : files) {
        if (f.shortName83.size() != 11)
            qFatal("makeFatDisk: shortName83 must be 11 bytes");
        const int lfnEntries = (f.longName.size() + 12) / 13;
        if (quint32(entry + lfnEntries + 1) * 32 > g.rootEntries * 32)
            qFatal("makeFatDisk: root directory full");

        quint32 first = 0, count = 0;
        if (!f.contents.isEmpty() || clustersPerFile > 1) {
            quint32 need = (quint32(f.contents.size()) + clusterBytes - 1) / clusterBytes;
            count = qMax<quint32>(need, quint32(clustersPerFile));
            if (nextCluster + count > clusters + 2)
                qFatal("makeFatDisk: image out of space");
            first = nextCluster;
            for (quint32 i = 0; i < count; i++)
                fat[int(first + i)] = (i + 1 == count) ? 0xFFFF : quint16(first + i + 1);
            if (!f.contents.isEmpty())
                memcpy(part.data() + (dataStart + (first - 2) * g.secPerClus) * kSector,
                       f.contents.constData(), size_t(f.contents.size()));
            nextCluster += count;
        }

        // VFAT long name entries, last part first, directly before the short entry
        if (lfnEntries) {
            quint8 sum = 0;
            for (char c : f.shortName83)
                sum = quint8(((sum & 1) << 7) + (sum >> 1) + quint8(c));
            for (int n = lfnEntries; n >= 1; n--) {
                char *l = entryPtr();
                l[0] = char(n == lfnEntries ? (n | 0x40) : n);
                l[11] = char(0x0F);
                l[13] = char(sum);
                static const int offsets[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
                for (int k = 0; k < 13; k++) {
                    const int idx = (n - 1) * 13 + k;
                    quint16 ch = idx < f.longName.size() ? f.longName[idx].unicode()
                               : idx == f.longName.size() ? 0x0000 : 0xFFFF;
                    l[offsets[k]] = char(ch & 0xFF);
                    l[offsets[k] + 1] = char(ch >> 8);
                }
                entry++;
            }
        }

        char *e = entryPtr();
        memcpy(e, f.shortName83.constData(), 11);
        e[11] = char(f.attr);
        e[12] = char(f.ntRes);
        QByteArray tmp(32, '\0');
        put16(tmp, 26, quint16(first));
        put32(tmp, 28, quint32(f.contents.size()));
        memcpy(e + 26, tmp.constData() + 26, 6);
        entry++;
    }

    // Write the FAT copies
    QByteArray fatBytes(int(g.fatSectors) * kSector, '\0');
    if (kind == FatKind::Fat16) {
        for (int i = 0; i < fat.size(); i++)
            put16(fatBytes, i * 2, fat[i]);
    } else {
        for (int i = 0; i < fat.size(); i++) {
            quint16 v = fat[i] & 0x0FFF;
            if (fat[i] >= 0xFFF8) v = 0x0FFF - (fat[i] == 0xFFF8 ? 7 : 0);
            int off = i * 3 / 2;
            if (i % 2 == 0) {
                fatBytes[off] = char(v & 0xFF);
                fatBytes[off + 1] = char((uchar(fatBytes[off + 1]) & 0xF0) | (v >> 8));
            } else {
                fatBytes[off] = char((uchar(fatBytes[off]) & 0x0F) | ((v & 0x0F) << 4));
                fatBytes[off + 1] = char(v >> 4);
            }
        }
    }
    for (quint32 n = 0; n < numFats; n++)
        memcpy(part.data() + (reserved + n * g.fatSectors) * kSector, fatBytes.constData(), size_t(fatBytes.size()));

    // Disk: partition table + partition at LBA 2048
    QByteArray disk(int(kPartStart) * kSector, '\0');
    const quint32 partSectors = g.totalSectors;
    const quint32 mbrOff = 446;
    disk[510] = char(0x55); disk[511] = char(0xAA);
    if (!gpt) {
        disk[mbrOff] = char(0x00);
        disk[mbrOff + 4] = char(kind == FatKind::Fat12 ? 0x01 : 0x0E);
        put32(disk, mbrOff + 8, kPartStart);
        put32(disk, mbrOff + 12, partSectors);
    } else {
        // Protective MBR
        disk[mbrOff + 4] = char(0xEE);
        put32(disk, mbrOff + 8, 1);
        put32(disk, mbrOff + 12, kPartStart + partSectors - 1);

        // Partition entry array: 128 entries of 128 bytes at LBA 2
        QByteArray entries(128 * 128, '\0');
        static const uchar basicData[16] = {0xA2, 0xA0, 0xD0, 0xEB, 0xE5, 0xB9, 0x33, 0x44,
                                            0x87, 0xC0, 0x68, 0xB6, 0xB7, 0x26, 0x99, 0xC7};
        memcpy(entries.data(), basicData, 16);
        entries[16] = char(0x01);
        put64(entries, 32, kPartStart);
        put64(entries, 40, kPartStart + partSectors - 1);
        memcpy(disk.data() + 2 * kSector, entries.constData(), size_t(entries.size()));

        QByteArray hdr(92, '\0');
        memcpy(hdr.data(), "EFI PART", 8);
        put32(hdr, 8, 0x00010000);
        put32(hdr, 12, 92);
        put64(hdr, 24, 1);
        put64(hdr, 32, kPartStart + partSectors);
        put64(hdr, 40, 34);
        put64(hdr, 48, kPartStart + partSectors - 1);
        hdr[56] = char(0x02);
        put64(hdr, 72, 2);
        put32(hdr, 80, 128);
        put32(hdr, 84, 128);
        put32(hdr, 88, crc32(entries));
        put32(hdr, 16, crc32(hdr));
        memcpy(disk.data() + kSector, hdr.constData(), size_t(hdr.size()));
    }

    return disk + part;
}

QString writeTemp(QTemporaryFile &f, const QByteArray &bytes)
{
    if (!f.open())
        qFatal("writeTemp: cannot open temporary file");
    f.write(bytes);
    f.flush();
    return f.fileName();
}
