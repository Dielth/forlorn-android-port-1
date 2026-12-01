#include "FlPak.h"

#include <android/log.h>
#include <cstdio>
#include <cstring>

#define FLP_LOG(...) __android_log_print(ANDROID_LOG_INFO, "FLSPIKE", __VA_ARGS__)

namespace fl {

namespace {

const uint64_t kSeed = 0xF0121042A5C3D7E9ULL;     // debe coincidir con assets_pipeline/pak.py SEED
const uint64_t kGolden = 0x9E3779B97F4A7C15ULL;
const uint64_t kMul = 0x2545F4914F6CDD1DULL;

// xorshift64*: igual que pak.keystream(); estado 0 -> constante dorada
void xorStream(uint8_t* data, size_t n, uint64_t state) {
    if (state == 0) state = kGolden;
    uint64_t x = state;
    size_t i = 0;
    while (i < n) {
        x ^= x >> 12;
        x ^= x << 25;
        x ^= x >> 27;
        const uint64_t out = x * kMul;
        for (int b = 0; b < 8 && i < n; ++b, ++i) data[i] ^= static_cast<uint8_t>(out >> (8 * b));
    }
}

uint64_t fileState(uint32_t i) { return kSeed ^ ((static_cast<uint64_t>(i) + 1) * kGolden); }

bool readAt(AAsset* a, uint64_t off, void* dst, uint64_t n) {
    if (AAsset_seek64(a, static_cast<off64_t>(off), SEEK_SET) < 0) return false;
    uint8_t* p = static_cast<uint8_t*>(dst);
    while (n > 0) {
        const int r = AAsset_read(a, p, static_cast<size_t>(n > (1u << 20) ? (1u << 20) : n));
        if (r <= 0) return false;
        p += r;
        n -= static_cast<uint64_t>(r);
    }
    return true;
}

}  // namespace

uint32_t crc32(const uint8_t* p, size_t n) {
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        init = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

PakArchive::~PakArchive() {
    if (asset_) AAsset_close(asset_);
}

bool PakArchive::open(AAssetManager* am, const char* assetName, std::string* err) {
    auto fail = [&](const char* m) { if (err) *err = m; return false; };
    if (!am) return fail("AAssetManager nulo");
    asset_ = AAssetManager_open(am, assetName, AASSET_MODE_RANDOM);
    if (!asset_) return fail("no se pudo abrir el pak como asset");
    const uint64_t len = static_cast<uint64_t>(AAsset_getLength64(asset_));
    fileBytes_ = len;
    uint8_t head[32];
    if (len < 32 || !readAt(asset_, 0, head, 32)) return fail("cabecera ilegible");
    if (memcmp(head, "FLPK", 4) != 0) return fail("magic invalido");
    uint32_t version, count, hcrc;
    uint64_t indexOff, indexSize;
    memcpy(&version, head + 4, 4);
    memcpy(&count, head + 8, 4);
    memcpy(&indexOff, head + 12, 8);
    memcpy(&indexSize, head + 20, 8);
    // la cabecera real es: magic(4) version(4) count(4) index_off(8) index_size(8) = 28 bytes, luego crc32(4)
    memcpy(&hcrc, head + 28, 4);
    if (version != 1) return fail("version de pak no soportada");
    if (crc32(head, 28) != hcrc) return fail("cabecera corrupta (CRC)");
    if (indexOff > len || indexSize > len - indexOff) return fail("indice fuera de rango");
    std::vector<uint8_t> idx(static_cast<size_t>(indexSize));
    if (!readAt(asset_, indexOff, idx.data(), indexSize)) return fail("indice ilegible");
    xorStream(idx.data(), idx.size(), kSeed);

    size_t pos = 0;
    for (uint32_t i = 0; i < count; ++i) {
        if (pos + 2 > idx.size()) return fail("indice truncado");
        uint16_t nl;
        memcpy(&nl, &idx[pos], 2);
        pos += 2;
        if (pos + nl + 20 > idx.size()) return fail("indice truncado");
        std::string name(reinterpret_cast<const char*>(&idx[pos]), nl);
        pos += nl;
        Entry e;
        memcpy(&e.off, &idx[pos], 8);
        memcpy(&e.size, &idx[pos + 8], 8);
        memcpy(&e.crc, &idx[pos + 16], 4);
        pos += 20;
        e.index = i;
        if (e.off > len || e.size > len - e.off) return fail("entrada fuera de rango");
        entries_[name] = e;
    }
    return true;
}

int64_t PakArchive::sizeOf(const std::string& name) const {
    auto it = entries_.find(name);
    return it == entries_.end() ? -1 : static_cast<int64_t>(it->second.size);
}

bool PakArchive::read(const std::string& name, std::vector<uint8_t>& out, std::string* err) const {
    auto fail = [&](const char* m) { if (err) *err = m; return false; };
    auto it = entries_.find(name);
    if (it == entries_.end()) return fail("no esta en el pak");
    const Entry& e = it->second;
    out.assign(static_cast<size_t>(e.size), 0);
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (!readAt(asset_, e.off, out.data(), e.size)) return fail("lectura del pak fallo");
    }
    xorStream(out.data(), out.size(), fileState(e.index));
    if (crc32(out.data(), out.size()) != e.crc) return fail("CRC incorrecto");
    return true;
}

// ------------------------------------------------------------------ FileUtils

bool FlPakFileUtils::openPak(const char* assetName) {
    std::string err;
    pakOpen_ = pak_.open(cocos2d::FileUtilsAndroid::getAssetManager(), assetName, &err);
    if (!pakOpen_) FLP_LOG("PAK abrir FALLO: %s", err.c_str());
    else FLP_LOG("PAK abierto: %zu archivos, %.1f MB", pak_.count(), pak_.fileBytes() / 1048576.0);
    return pakOpen_;
}

std::string FlPakFileUtils::normalize(const std::string& p) {
    static const std::string kRoot = "assets/";
    if (p.compare(0, kRoot.size(), kRoot) == 0) return p.substr(kRoot.size());
    return p;
}

cocos2d::FileUtils::Status FlPakFileUtils::getContents(const std::string& filename, cocos2d::ResizableBuffer* buffer) const {
    if (pakOpen_ && buffer) {
        const std::string key = normalize(filename);
        if (pak_.contains(key)) {
            std::vector<uint8_t> data;
            std::string err;
            if (!pak_.read(key, data, &err)) {
                FLP_LOG("PAK lectura FALLO %s: %s", key.c_str(), err.c_str());
                return cocos2d::FileUtils::Status::ReadFailed;     // defensivo: sin crash, el llamador usa sustituto
            }
            buffer->resize(data.size());
            if (!data.empty()) memcpy(buffer->buffer(), data.data(), data.size());
            return cocos2d::FileUtils::Status::OK;
        }
    }
    return cocos2d::FileUtilsAndroid::getContents(filename, buffer);
}

long FlPakFileUtils::getFileSize(const std::string& filepath) const {
    if (pakOpen_) {
        const int64_t s = pak_.sizeOf(normalize(filepath));
        if (s >= 0) return static_cast<long>(s);
    }
    return cocos2d::FileUtilsAndroid::getFileSize(filepath);
}

bool FlPakFileUtils::isFileExistInternal(const std::string& strFilePath) const {
    if (strFilePath.empty()) return false;
    if (pakOpen_ && pak_.contains(normalize(strFilePath))) return true;
    // misma logica que FileUtilsAndroid (la funcion base es privada): ruta absoluta o asset del APK
    if (strFilePath[0] == '/') {
        FILE* f = fopen(strFilePath.c_str(), "rb");
        if (!f) return false;
        fclose(f);
        return true;
    }
    AAssetManager* am = cocos2d::FileUtilsAndroid::getAssetManager();
    if (!am) return false;
    const std::string rel = normalize(strFilePath);
    AAsset* a = AAssetManager_open(am, rel.c_str(), AASSET_MODE_UNKNOWN);
    if (!a) return false;
    AAsset_close(a);
    return true;
}

}  // namespace fl
