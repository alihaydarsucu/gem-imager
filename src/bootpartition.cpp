/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (C) 2026 T3 Gemstone
 */

#include "bootpartition.h"
#include "devicewrapper.h"
#include "devicewrapperfatpartition.h"

static const char *const bootBinaryNames[3] = {"tiboot3.bin", "tispl.bin", "u-boot.img"};

BootBinaries readBootBinaries(const QString &rawImagePath)
{
    BootBinaries result;
    DeviceWrapperFile f;
    f.setFileName(rawImagePath);
    if (!f.open(QIODevice::ReadOnly)) {
        result.reason = f.errorString();
        return result;
    }

    DeviceWrapperFatPartition *fat = nullptr;
    try {
        DeviceWrapper dw(&f);
        fat = dw.fatPartition(1);
        for (int i = 0; i < 3; i++) {
            if (!fat->fileExists(bootBinaryNames[i])) {
                result.reason = QString("%1 is not on the boot partition").arg(bootBinaryNames[i]);
                return result;
            }
        }
        for (int i = 0; i < 3; i++) {
            result.contents[i] = fat->readFile(bootBinaryNames[i]);
            if (result.contents[i].isEmpty())
                throw std::runtime_error(QString("%1 is empty").arg(bootBinaryNames[i]).toStdString());
        }
        result.result = BootBinariesResult::Found;
    } catch (FatUnsupportedError &e) {
        result.result = BootBinariesResult::Unreadable;
        result.reason = e.what();
    } catch (NoPartitionError &e) {
        result.reason = e.what();
    } catch (NoFatFileSystemError &e) {
        result.reason = e.what();
    } catch (std::exception &e) {
        /* Before fatPartition() returned or fileExists() answered: not a disk
           image that can be looked into. Afterwards: a FAT that fails to read. */
        if (fat) {
            result.result = BootBinariesResult::Unreadable;
            for (QByteArray &c : result.contents)
                c.clear();
        }
        result.reason = e.what();
    }
    return result;
}

BootPartitionInspection inspectBootPartition(const QString &rawImagePath)
{
    BootPartitionInspection result;
    DeviceWrapperFile f;
    f.setFileName(rawImagePath);
    if (!f.open(QIODevice::ReadOnly)) {
        /* Says nothing about the boot partition, and may pass (a file still
           being copied, or held by a virus scanner): the write reports it */
        result.support = CustomizationSupport::NotInspected;
        result.reason = f.errorString();
        return result;
    }

    DeviceWrapperFatPartition *fat = nullptr;
    try {
        DeviceWrapper dw(&f);
        fat = dw.fatPartition(1);
        const bool gemstone = fat->fileExists("config.ini")
                              || fat->fileExists("gemstone-image-rd-t3-gem-o1.cpio.gz")
                              || fat->fileExists("gemstone-image-rd-beagley-ai.cpio.gz");
        result.support = gemstone ? CustomizationSupport::Supported : CustomizationSupport::NotGemstone;
    } catch (FatUnsupportedError &e) {
        result.support = CustomizationSupport::Unreadable;
        result.reason = e.what();
    } catch (NoPartitionError &e) {
        result.support = CustomizationSupport::NotGemstone;
        result.reason = e.what();
    } catch (NoFatFileSystemError &e) {
        result.support = CustomizationSupport::NotGemstone;
        result.reason = e.what();
    } catch (std::exception &e) {
        result.support = fat ? CustomizationSupport::Unreadable : CustomizationSupport::NotGemstone;
        result.reason = e.what();
    }
    return result;
}
