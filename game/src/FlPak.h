// Lector C++ del paquete FLPK1 (ver assets_pipeline/pak.py para el formato).
// HONESTIDAD: ofuscacion contra extraccion casual, no seguridad.
#pragma once

#include "platform/android/CCFileUtils-android.h"
#include <android/asset_manager.h>

#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace fl {

uint32_t crc32(const uint8_t* p, size_t n);

class PakArchive {
public:
    ~PakArchive();
    // Abre el pak como asset del APK (debe ir sin comprimir: noCompress 'pak').
    bool open(AAssetManager* am, const char* assetName, std::string* err);
    bool contains(const std::string& name) const { return entries_.count(name) != 0; }
    int64_t sizeOf(const std::string& name) const;
    // Lee y des-ofusca el archivo; verifica CRC32. Nunca devuelve punteros nulos: falla con false + err.
    bool read(const std::string& name, std::vector<uint8_t>& out, std::string* err) const;
    size_t count() const { return entries_.size(); }
    uint64_t fileBytes() const { return fileBytes_; }

private:
    struct Entry { uint64_t off; uint64_t size; uint32_t crc; uint32_t index; };
    AAsset* asset_ = nullptr;
    mutable std::mutex mu_;           // un solo AAsset compartido: lecturas serializadas
    std::unordered_map<std::string, Entry> entries_;
    uint64_t fileBytes_ = 0;
};

// FileUtils que sirve primero desde el pak y, si el archivo no esta, cae al comportamiento normal.
class FlPakFileUtils : public cocos2d::FileUtilsAndroid {
public:
    bool openPak(const char* assetName);
    const PakArchive& pak() const { return pak_; }

    cocos2d::FileUtils::Status getContents(const std::string& filename, cocos2d::ResizableBuffer* buffer) const override;
    long getFileSize(const std::string& filepath) const override;

private:
    bool isFileExistInternal(const std::string& strFilePath) const override;
    static std::string normalize(const std::string& p);
    PakArchive pak_;
    bool pakOpen_ = false;
};

}  // namespace fl
