#pragma once
// StarBoot CoreUtils.hpp — Zero-dependency portable C++17 crypto, partition, crash-dump,
// BCD, BitLocker, and write-ahead transaction journal primitives.
// Compiles cleanly on both Windows (MinGW-w64 / MSVC) and Linux (GCC / Clang) for native unit tests.

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <sstream>
#include <string>
#include <vector>

namespace starboot {

// ============================================================================
// 1. Pure C++17 SHA-256 (FIPS 180-4) — Zero external crypto DLL dependencies
// ============================================================================
class Sha256 {
public:
    Sha256() { Reset(); }

    void Reset() {
        h_[0] = 0x6a09e667u; h_[1] = 0xbb67ae85u; h_[2] = 0x3c6ef372u; h_[3] = 0xa54ff53au;
        h_[4] = 0x510e527fu; h_[5] = 0x9b05688cu; h_[6] = 0x1f83d9abu; h_[7] = 0x5be0cd19u;
        totalBytes_ = 0;
        bufLen_ = 0;
    }

    void Update(const void* data, size_t len) {
        const auto* p = static_cast<const uint8_t*>(data);
        totalBytes_ += len;
        if (bufLen_ > 0) {
            const size_t take = std::min(len, 64 - bufLen_);
            std::memcpy(buf_ + bufLen_, p, take);
            bufLen_ += take;
            p += take;
            len -= take;
            if (bufLen_ == 64) {
                Transform(buf_);
                bufLen_ = 0;
            }
        }
        while (len >= 64) {
            Transform(p);
            p += 64;
            len -= 64;
        }
        if (len > 0) {
            std::memcpy(buf_, p, len);
            bufLen_ = len;
        }
    }

    std::array<uint8_t, 32> Final() {
        uint8_t pad[64] = {};
        pad[0] = 0x80;
        const uint64_t bitLen = totalBytes_ * 8ULL;
        const size_t padLen = (bufLen_ < 56) ? (56 - bufLen_) : (120 - bufLen_);
        Update(pad, padLen);
        uint8_t lenBytes[8];
        for (int i = 0; i < 8; ++i)
            lenBytes[i] = static_cast<uint8_t>((bitLen >> ((7 - i) * 8)) & 0xFFu);
        Update(lenBytes, 8);
        std::array<uint8_t, 32> out{};
        for (int i = 0; i < 8; ++i) {
            out[i * 4 + 0] = static_cast<uint8_t>((h_[i] >> 24) & 0xFFu);
            out[i * 4 + 1] = static_cast<uint8_t>((h_[i] >> 16) & 0xFFu);
            out[i * 4 + 2] = static_cast<uint8_t>((h_[i] >> 8) & 0xFFu);
            out[i * 4 + 3] = static_cast<uint8_t>(h_[i] & 0xFFu);
        }
        return out;
    }

    static std::string ToHex(const std::array<uint8_t, 32>& digest) {
        static const char kHex[] = "0123456789abcdef";
        std::string s(64, '0');
        for (size_t i = 0; i < 32; ++i) {
            s[i * 2]     = kHex[(digest[i] >> 4) & 0xFu];
            s[i * 2 + 1] = kHex[digest[i] & 0xFu];
        }
        return s;
    }

    static std::wstring ToWHex(const std::array<uint8_t, 32>& digest) {
        const std::string hex = ToHex(digest);
        return std::wstring(hex.begin(), hex.end());
    }

    static std::string HashHex(const void* data, size_t len) {
        Sha256 ctx;
        ctx.Update(data, len);
        return ToHex(ctx.Final());
    }

    static std::string HashHex(const std::string& data) {
        return HashHex(data.data(), data.size());
    }

private:
    static inline uint32_t RotR(uint32_t x, uint32_t n) { return (x >> n) | (x << (32u - n)); }

    void Transform(const uint8_t block[64]) {
        static const uint32_t k[64] = {
            0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
            0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
            0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
            0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
            0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
            0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
            0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
            0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
        };
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = (uint32_t(block[i * 4]) << 24) | (uint32_t(block[i * 4 + 1]) << 16) |
                   (uint32_t(block[i * 4 + 2]) << 8) | uint32_t(block[i * 4 + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = RotR(w[i - 15], 7) ^ RotR(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = RotR(w[i - 2], 17) ^ RotR(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3];
        uint32_t e = h_[4], f = h_[5], g = h_[6], h = h_[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = RotR(e, 6) ^ RotR(e, 11) ^ RotR(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t t1 = h + S1 + ch + k[i] + w[i];
            uint32_t S0 = RotR(a, 2) ^ RotR(a, 13) ^ RotR(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        h_[0] += a; h_[1] += b; h_[2] += c; h_[3] += d;
        h_[4] += e; h_[5] += f; h_[6] += g; h_[7] += h;
    }

    uint32_t h_[8]{};
    uint64_t totalBytes_ = 0;
    uint8_t buf_[64]{};
    size_t bufLen_ = 0;
};

// ============================================================================
// 2. IEEE 802.3 CRC32 (for GPT header & partition entry table verification)
// ============================================================================
inline uint32_t Crc32(const void* data, size_t len, uint32_t seed = 0u) {
    uint32_t crc = ~seed;
    const auto* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < len; ++i) {
        crc ^= p[i];
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

// ============================================================================
// 3. Little-endian readers & Safe Quoting / GUID / Path Utilities
// ============================================================================
inline uint16_t ReadLe16(const uint8_t* p) {
    return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}
inline uint32_t ReadLe32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
inline uint64_t ReadLe64(const uint8_t* p) {
    return uint64_t(ReadLe32(p)) | (uint64_t(ReadLe32(p + 4)) << 32);
}
inline void WriteLe32(uint8_t* p, uint32_t v) {
    p[0] = uint8_t(v & 0xFFu); p[1] = uint8_t((v >> 8) & 0xFFu);
    p[2] = uint8_t((v >> 16) & 0xFFu); p[3] = uint8_t((v >> 24) & 0xFFu);
}
inline void WriteLe64(uint8_t* p, uint64_t v) {
    WriteLe32(p, uint32_t(v & 0xFFFFFFFFu));
    WriteLe32(p + 4, uint32_t(v >> 32));
}

inline bool IsValidGuidW(const std::wstring& s) {
    if (s.size() != 38 || s.front() != L'{' || s.back() != L'}') return false;
    for (size_t i = 1; i < 37; ++i) {
        if (i == 9 || i == 14 || i == 19 || i == 24) {
            if (s[i] != L'-') return false;
        } else {
            wchar_t c = s[i];
            bool hex = (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f') || (c >= L'A' && c <= L'F');
            if (!hex) return false;
        }
    }
    return true;
}

inline std::wstring ExtractFirstGuidW(const std::wstring& text) {
    for (size_t pos = 0; pos < text.size(); ++pos) {
        if (text[pos] == L'{' && pos + 38 <= text.size()) {
            std::wstring cand = text.substr(pos, 38);
            if (IsValidGuidW(cand)) return cand;
        }
    }
    return L"";
}

inline std::wstring QuoteCommandArgW(const std::wstring& value) {
    if (value.empty() || value.find_first_of(L"\"\r\n") != std::wstring::npos) return L"";
    const size_t last = value.find_last_not_of(L'\\');
    const size_t trailing = (last == std::wstring::npos) ? value.size() : (value.size() - last - 1);
    return L"\"" + value + std::wstring(trailing, L'\\') + L"\"";
}

// Converts standard local Win32 paths to \\?\ extended-length paths for >260-char resilience.
inline std::wstring ToExtendedPathW(const std::wstring& path) {
    if (path.empty()) return L"";
    if (path.compare(0, 4, L"\\\\?\\") == 0 || path.compare(0, 4, L"\\\\.\\") == 0) return path;
    if (path.size() >= 2 && path[0] == L'\\' && path[1] == L'\\')
        return L"\\\\?\\UNC\\" + path.substr(2);
    if (path.size() >= 3 && path[1] == L':' && (path[2] == L'\\' || path[2] == L'/')) {
        std::wstring clean = path;
        std::replace(clean.begin(), clean.end(), L'/', L'\\');
        return L"\\\\?\\" + clean;
    }
    return path;
}

inline std::wstring TrimW(const std::wstring& s) {
    const size_t b = s.find_first_not_of(L" \t\r\n");
    if (b == std::wstring::npos) return L"";
    const size_t e = s.find_last_not_of(L" \t\r\n");
    return s.substr(b, e - b + 1);
}

inline std::wstring ToLowerW(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

inline std::wstring ToUpperW(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(std::towupper(c));
    return s;
}

// ============================================================================
// 4. BitLocker Volume Boot Sector Signature Detector (-FVE-FS-)
// ============================================================================
inline bool IsBitLockerBootSector(const uint8_t* sector, size_t len) {
    if (!sector || len < 16) return false;
    return std::memcmp(sector + 3, "-FVE-FS-", 8) == 0;
}

// ============================================================================
// 5. MBR & GPT Header/Table Parser + CRC32 Validator + Mirror Repair Planner
//    Supports both 512-byte legacy and 4096-byte (4Kn) sector disks.
// ============================================================================
struct MbrPartitionRecord {
    uint8_t bootIndicator = 0;
    uint8_t partitionType = 0;
    uint32_t startLba = 0;
    uint32_t sectorCount = 0;
};

struct MbrAnalysis {
    bool validSignature = false;
    bool isProtectiveGpt = false;
    bool hasActivePartition = false;
    uint32_t diskSignature = 0;
    std::array<MbrPartitionRecord, 4> entries{};
};

inline MbrAnalysis ParseMbrSector(const uint8_t* sector, size_t len) {
    MbrAnalysis out;
    if (!sector || len < 512) return out;
    out.validSignature = (sector[510] == 0x55 && sector[511] == 0xAA);
    out.diskSignature = ReadLe32(sector + 440);
    int nonEmpty = 0;
    for (int i = 0; i < 4; ++i) {
        const uint8_t* p = sector + 446 + i * 16;
        out.entries[i].bootIndicator = p[0];
        out.entries[i].partitionType = p[4];
        out.entries[i].startLba      = ReadLe32(p + 8);
        out.entries[i].sectorCount   = ReadLe32(p + 12);
        if (p[4] != 0) ++nonEmpty;
        if (p[0] == 0x80) out.hasActivePartition = true;
        if (p[4] == 0xEE) out.isProtectiveGpt = true;
    }
    if (nonEmpty > 1 && out.isProtectiveGpt) {
        // Hybrid MBR; keep protective flag true only if type 0xEE present
    }
    return out;
}

struct GptHeaderInfo {
    bool validSignature = false;
    bool headerCrcValid = false;
    bool entriesCrcValid = false;
    uint32_t revision = 0;
    uint32_t headerSize = 0;
    uint32_t storedHeaderCrc = 0;
    uint32_t computedHeaderCrc = 0;
    uint64_t myLba = 0;
    uint64_t alternateLba = 0;
    uint64_t firstUsableLba = 0;
    uint64_t lastUsableLba = 0;
    uint8_t diskGuid[16]{};
    uint64_t partitionEntryLba = 0;
    uint32_t numPartitionEntries = 0;
    uint32_t sizeOfPartitionEntry = 0;
    uint32_t storedEntriesCrc = 0;
    uint32_t computedEntriesCrc = 0;

    bool IsFullyValid() const { return validSignature && headerCrcValid && entriesCrcValid; }
};

inline GptHeaderInfo ParseGptHeader(const uint8_t* headerSector, size_t sectorSize,
                                    const uint8_t* entriesData = nullptr, size_t entriesBytes = 0) {
    GptHeaderInfo info;
    if (!headerSector || sectorSize < 92) return info;
    if (std::memcmp(headerSector, "EFI PART", 8) != 0) return info;
    info.validSignature = true;
    info.revision = ReadLe32(headerSector + 8);
    info.headerSize = ReadLe32(headerSector + 12);
    info.storedHeaderCrc = ReadLe32(headerSector + 16);
    if (info.headerSize < 92 || info.headerSize > sectorSize) return info;

    std::vector<uint8_t> tmp(headerSector, headerSector + info.headerSize);
    WriteLe32(tmp.data() + 16, 0);
    info.computedHeaderCrc = Crc32(tmp.data(), tmp.size());
    info.headerCrcValid = (info.computedHeaderCrc == info.storedHeaderCrc);

    info.myLba                = ReadLe64(headerSector + 24);
    info.alternateLba         = ReadLe64(headerSector + 32);
    info.firstUsableLba       = ReadLe64(headerSector + 40);
    info.lastUsableLba        = ReadLe64(headerSector + 48);
    std::memcpy(info.diskGuid, headerSector + 56, 16);
    info.partitionEntryLba    = ReadLe64(headerSector + 72);
    info.numPartitionEntries  = ReadLe32(headerSector + 80);
    info.sizeOfPartitionEntry = ReadLe32(headerSector + 84);
    info.storedEntriesCrc     = ReadLe32(headerSector + 88);

    const uint64_t needed = uint64_t(info.numPartitionEntries) * uint64_t(info.sizeOfPartitionEntry);
    if (entriesData && needed > 0 && entriesBytes >= needed) {
        info.computedEntriesCrc = Crc32(entriesData, static_cast<size_t>(needed));
        info.entriesCrcValid = (info.computedEntriesCrc == info.storedEntriesCrc);
    }
    return info;
}

enum class GptRepairAction {
    Healthy,
    RepairPrimaryFromBackup,
    RepairBackupFromPrimary,
    BothCorrupt
};

struct GptAuditResult {
    GptHeaderInfo primary;
    GptHeaderInfo backup;
    GptRepairAction action = GptRepairAction::BothCorrupt;
    bool guidsMatch = false;
    bool tablesMatch = false;
};

inline GptAuditResult AuditGptPair(const uint8_t* priHdr, const uint8_t* priEntries, size_t priEntriesLen,
                                   const uint8_t* bakHdr, const uint8_t* bakEntries, size_t bakEntriesLen,
                                   size_t sectorSize) {
    GptAuditResult res;
    res.primary = ParseGptHeader(priHdr, sectorSize, priEntries, priEntriesLen);
    res.backup  = ParseGptHeader(bakHdr, sectorSize, bakEntries, bakEntriesLen);
    res.guidsMatch = (std::memcmp(res.primary.diskGuid, res.backup.diskGuid, 16) == 0);
    res.tablesMatch = res.primary.IsFullyValid() && res.backup.IsFullyValid() &&
                      (res.primary.storedEntriesCrc == res.backup.storedEntriesCrc) && res.guidsMatch;
    if (res.primary.IsFullyValid() && res.backup.IsFullyValid() && res.tablesMatch) {
        res.action = GptRepairAction::Healthy;
    } else if (!res.primary.IsFullyValid() && res.backup.IsFullyValid()) {
        res.action = GptRepairAction::RepairPrimaryFromBackup;
    } else if (res.primary.IsFullyValid() && (!res.backup.IsFullyValid() || !res.tablesMatch)) {
        res.action = GptRepairAction::RepairBackupFromPrimary;
    } else {
        res.action = GptRepairAction::BothCorrupt;
    }
    return res;
}

// Reconstructs a valid mirrored GPT header sector (swapping myLba <-> alternateLba,
// updating partitionEntryLba, and recomputing header CRC32).
inline std::vector<uint8_t> BuildMirroredGptHeader(const uint8_t* validHdr, size_t sectorSize,
                                                   uint64_t targetMyLba, uint64_t targetAltLba,
                                                   uint64_t targetEntriesLba) {
    std::vector<uint8_t> out(sectorSize, 0);
    if (!validHdr || sectorSize < 92) return out;
    const uint32_t hdrSize = ReadLe32(validHdr + 12);
    if (hdrSize < 92 || hdrSize > sectorSize) return out;
    std::memcpy(out.data(), validHdr, hdrSize);
    WriteLe64(out.data() + 24, targetMyLba);
    WriteLe64(out.data() + 32, targetAltLba);
    WriteLe64(out.data() + 72, targetEntriesLba);
    WriteLe32(out.data() + 16, 0);
    const uint32_t crc = Crc32(out.data(), hdrSize);
    WriteLe32(out.data() + 16, crc);
    return out;
}

// ============================================================================
// 6. Offline BSOD Crash Dump Parser (MDMP Minidump + PAGEDUMP/PAGEDU64)
//    Zero WinDbg dependency — works completely offline in WinRE/WinPE!
// ============================================================================
struct BugCheckAdvice {
    uint32_t code;
    const wchar_t* symbol;
    const wchar_t* cause;
    const wchar_t* action;
};

inline const BugCheckAdvice* LookupBugCheck(uint32_t code) {
    static const BugCheckAdvice kDb[] = {
        {0x0000007Bu, L"INACCESSIBLE_BOOT_DEVICE",
         L"Windows lost access to its boot disk/partition during startup (AHCI/NVMe/VMD driver, storage filter, or BCD mismatch).",
         L"Run StarBoot 0x7B Offline Diagnostics: verify storage driver Start=0, check UpperFilters/LowerFilters, inject VMD/NVMe INF, or rebuild BCD."},
        {0x000000EDu, L"UNMOUNTABLE_BOOT_VOLUME",
         L"NTFS boot volume metadata is damaged or storage controller/SSD is failing.",
         L"Check SMART health first, copy important files via File Manager, then run read-only CHKDSK before attempting CHKDSK /f or BCD repair."},
        {0x00000074u, L"BAD_SYSTEM_CONFIG_INFO",
         L"The offline SYSTEM registry hive is corrupt or BCD memory/CPU limits are invalid.",
         L"Validate offline SYSTEM hive in Diagnostics, restore from RegBack or VSS Shadow Copy, and clear BCD truncatememory/numproc flags."},
        {0x000000EFu, L"CRITICAL_PROCESS_DIED",
         L"A critical Windows user-mode process (csrss/wininit/lsass) crashed due to corrupt system files or bad update/driver.",
         L"Run Pending Update Rollback (DISM /RevertPendingActions), offline SFC, and check Third-Party Driver Quarantine."},
        {0x0000007Eu, L"SYSTEM_THREAD_EXCEPTION_NOT_HANDLED",
         L"A kernel system thread generated an unhandled exception (often a faulty driver or graphics/storage filter).",
         L"Inspect the suspect driver below and quarantine it in Offline Diagnostics, or boot into a cloned Safe Mode entry."},
        {0x0000003Bu, L"SYSTEM_SERVICE_EXCEPTION",
         L"Exception while transitioning from non-privileged to privileged kernel code (commonly GPU, AV, or filter driver).",
         L"Quarantine suspect third-party driver or roll back pending Windows updates."},
        {0x000000D1u, L"DRIVER_IRQL_NOT_LESS_OR_EQUAL",
         L"A kernel-mode driver accessed pageable memory at high IRQL.",
         L"Quarantine the faulting third-party .sys driver in Offline Diagnostics."},
        {0x00000050u, L"PAGE_FAULT_IN_NONPAGED_AREA",
         L"Invalid system memory reference by a driver, AV software, or failing RAM/NTFS volume.",
         L"Quarantine suspect driver, check disk SMART health, and test RAM."},
        {0x0000001Eu, L"KMODE_EXCEPTION_NOT_HANDLED",
         L"Unhandled kernel-mode exception in a driver or firmware interface.",
         L"Quarantine suspect third-party driver and inspect Safe Mode boot."},
        {0x0000001Au, L"MEMORY_MANAGEMENT",
         L"Severe memory management error (defective RAM, pagefile corruption, or storage I/O error).",
         L"Back up critical files first, check SMART health, and run memory diagnostics."},
        {0x0000000Au, L"IRQL_NOT_LESS_OR_EQUAL",
         L"Kernel or driver accessed invalid memory at raised IRQL.",
         L"Quarantine the suspect third-party driver or boot Safe Mode."},
        {0x0000009Fu, L"DRIVER_POWER_STATE_FAILURE",
         L"A driver failed to complete a power IRP transition (sleep/hibernate/shutdown).",
         L"Identify the blocked driver and quarantine or update it."},
        {0x00000133u, L"DPC_WATCHDOG_VIOLATION",
         L"A driver stayed at DISPATCH_LEVEL too long (often NVMe/SATA firmware or GPU/Wi-Fi driver).",
         L"Check storage driver version, SSD SMART health, and quarantine suspect driver."},
        {0x00000116u, L"VIDEO_TDR_FAILURE",
         L"Display driver stopped responding and failed to reset.",
         L"Boot into Safe Mode (via Advanced Boot -> Add Safe Mode entry) and reinstall GPU driver."},
        {0x00000139u, L"KERNEL_SECURITY_CHECK_FAILURE",
         L"Kernel detected stack buffer/list corruption (driver bug or RAM error).",
         L"Quarantine suspect third-party driver and run offline SFC."},
        {0x00000154u, L"UNEXPECTED_STORE_EXCEPTION",
         L"Kernel memory store caught an unexpected exception (often failing SSD/NVMe or disk driver).",
         L"Check SMART health immediately and rescue user files before repairing."},
        {0x000000F4u, L"CRITICAL_OBJECT_TERMINATION",
         L"Critical system process or thread exited unexpectedly (SSD disconnect or system file damage).",
         L"Check drive cables/SMART health and run offline SFC."},
        {0x000000C5u, L"DRIVER_CORRUPTED_EXPOOL",
         L"Driver corrupted kernel pool memory.",
         L"Quarantine suspect third-party driver."},
        {0x000000C2u, L"BAD_POOL_CALLER",
         L"Driver made an invalid kernel pool request.",
         L"Quarantine suspect third-party driver."},
        {0x00000024u, L"NTFS_FILE_SYSTEM",
         L"Failure inside ntfs.sys (corrupted NTFS metadata or bad sectors).",
         L"Rescue files via File Manager first (Bad-Sector Rescue mode), then run CHKDSK."},
        {0x000000F7u, L"DRIVER_OVERRAN_STACK_BUFFER",
         L"A driver overran a stack-based buffer.",
         L"Quarantine suspect third-party driver."},
        {0x00000051u, L"REGISTRY_ERROR",
         L"Critical registry hive I/O or structural corruption.",
         L"Restore offline registry hive from RegBack or VSS Shadow Copy."},
        {0xC000021Au, L"WINLOGON_FATAL_ERROR",
         L"Winlogon or CSRSS terminated unexpectedly (often unsigned/corrupt system DLL or bad update).",
         L"Revert pending Windows updates (DISM /RevertPendingActions) and run offline SFC."},
        {0x00000124u, L"WHEA_UNCORRECTABLE_ERROR",
         L"Fatal hardware error reported by CPU/PCIe/NVMe/memory.",
         L"Check thermals, overclock/BIOS defaults, and SSD/RAM health before modifying OS."},
        {0x00000109u, L"CRITICAL_STRUCTURE_CORRUPTION",
         L"Kernel PatchGuard detected modification of critical kernel code/data (driver or RAM).",
         L"Quarantine suspect third-party kernel driver and test RAM."},
        {0x00000119u, L"VIDEO_SCHEDULER_INTERNAL_ERROR",
         L"GPU scheduler detected fatal violation.",
         L"Boot Safe Mode and reinstall graphics driver."},
        {0x000001EBu, L"SECURE_PCI_CONFIG_SPACE_ACCESS_VIOLATION",
         L"Driver violated HVCI/VBS PCI configuration policy.",
         L"Update or quarantine the offending driver."},
        {0x000000E2u, L"MANUALLY_INITIATED_CRASH",
         L"Crash was manually triggered by keyboard or debugger.",
         L"No repair required unless diagnosing a hang."},
        {0x00000019u, L"BAD_POOL_HEADER",
         L"Kernel pool header corruption caused by a driver or hardware fault.",
         L"Quarantine suspect third-party driver."},
        {0x0000007Au, L"KERNEL_DATA_INPAGE_ERROR",
         L"Requested page of kernel data could not be read from disk/pagefile (dying drive or cable).",
         L"Check SMART health immediately and rescue files via Bad-Sector Rescue mode."}
    };
    for (const auto& entry : kDb) {
        if (entry.code == code) return &entry;
    }
    return nullptr;
}

inline uint32_t ParseStopCodeText(const std::wstring& input) {
    std::wstring s = ToUpperW(TrimW(input));
    if (s.empty()) return 0;
    // Match symbolic names first
    if (s == L"INACCESSIBLE_BOOT_DEVICE" || s == L"7B") return 0x7Bu;
    if (s == L"UNMOUNTABLE_BOOT_VOLUME"  || s == L"ED") return 0xEDu;
    if (s == L"BAD_SYSTEM_CONFIG_INFO"   || s == L"74") return 0x74u;
    if (s == L"CRITICAL_PROCESS_DIED"    || s == L"EF") return 0xEFu;
    if (s == L"SYSTEM_THREAD_EXCEPTION_NOT_HANDLED" || s == L"7E") return 0x7Eu;
    if (s == L"SYSTEM_SERVICE_EXCEPTION" || s == L"3B") return 0x3Bu;
    if (s == L"DRIVER_IRQL_NOT_LESS_OR_EQUAL" || s == L"D1") return 0xD1u;
    if (s == L"PAGE_FAULT_IN_NONPAGED_AREA" || s == L"50") return 0x50u;
    if (s == L"KMODE_EXCEPTION_NOT_HANDLED" || s == L"1E") return 0x1Eu;
    if (s == L"MEMORY_MANAGEMENT" || s == L"1A") return 0x1Au;
    if (s == L"IRQL_NOT_LESS_OR_EQUAL" || s == L"0A" || s == L"A") return 0x0Au;
    if (s == L"DPC_WATCHDOG_VIOLATION" || s == L"133") return 0x133u;
    if (s == L"VIDEO_TDR_FAILURE" || s == L"116") return 0x116u;
    if (s == L"KERNEL_SECURITY_CHECK_FAILURE" || s == L"139") return 0x139u;
    if (s == L"UNEXPECTED_STORE_EXCEPTION" || s == L"154") return 0x154u;
    if (s == L"WHEA_UNCORRECTABLE_ERROR" || s == L"124") return 0x124u;
    if (s == L"NTFS_FILE_SYSTEM" || s == L"24") return 0x24u;
    if (s == L"REGISTRY_ERROR" || s == L"51") return 0x51u;
    if (s == L"WINLOGON_FATAL_ERROR" || s == L"C000021A") return 0xC000021Au;
    if (s == L"KERNEL_DATA_INPAGE_ERROR" || s == L"7A") return 0x7Au;

    if (s.compare(0, 2, L"0X") == 0) s = s.substr(2);
    if (s.empty() || s.size() > 8) return 0;
    uint32_t val = 0;
    for (wchar_t c : s) {
        val <<= 4;
        if (c >= L'0' && c <= L'9') val |= uint32_t(c - L'0');
        else if (c >= L'A' && c <= L'F') val |= uint32_t(c - L'A' + 10);
        else return 0;
    }
    return val;
}

struct DumpModule {
    std::wstring name;
    uint64_t baseAddr = 0;
    uint32_t size = 0;
};

struct CrashDumpAnalysis {
    bool valid = false;
    std::wstring format;      // L"Minidump (MDMP)", L"Kernel Dump (PAGEDU64)", L"Kernel Dump (PAGEDUMP)"
    uint32_t bugCheckCode = 0;
    uint64_t params[4] = {};
    uint32_t timestamp = 0;
    uint32_t majorVersion = 0;
    uint32_t minorVersion = 0;
    uint32_t buildNumber = 0;
    uint16_t arch = 0;        // 9 = x64, 0 = x86, 12 = ARM64
    uint64_t exceptionAddress = 0;
    std::wstring suspectModule;
    std::vector<DumpModule> modules;
    std::wstring error;
};

inline CrashDumpAnalysis ParseCrashDumpBytes(const uint8_t* data, size_t size) {
    CrashDumpAnalysis res;
    if (!data || size < 64) {
        res.error = L"Dump file is too small or unreadable.";
        return res;
    }

    // Format 1: Windows Kernel Dump (64-bit "PAGEDU64")
    if (std::memcmp(data, "PAGEDU64", 8) == 0 && size >= 0x80) {
        res.valid = true;
        res.format = L"Kernel Dump (PAGEDU64)";
        res.majorVersion = ReadLe32(data + 0x08);
        res.minorVersion = ReadLe32(data + 0x0C);
        res.buildNumber  = res.minorVersion;
        res.arch         = 9; // x64
        res.bugCheckCode = ReadLe32(data + 0x38);
        res.params[0]    = ReadLe64(data + 0x40);
        res.params[1]    = ReadLe64(data + 0x48);
        res.params[2]    = ReadLe64(data + 0x50);
        res.params[3]    = ReadLe64(data + 0x58);
        if (size >= 0x100) {
            // SystemTime (FILETIME) sits near 0xFB8 in full dumps; keep 0 if small header slice
        }
        return res;
    }

    // Format 2: Windows Kernel Dump (32-bit "PAGEDUMP")
    if (std::memcmp(data, "PAGEDUMP", 8) == 0 && size >= 0x40) {
        res.valid = true;
        res.format = L"Kernel Dump (PAGEDUMP)";
        res.majorVersion = ReadLe32(data + 0x08);
        res.minorVersion = ReadLe32(data + 0x0C);
        res.buildNumber  = res.minorVersion;
        res.arch         = 0; // x86
        res.bugCheckCode = ReadLe32(data + 0x20);
        res.params[0]    = ReadLe32(data + 0x24);
        res.params[1]    = ReadLe32(data + 0x28);
        res.params[2]    = ReadLe32(data + 0x2C);
        res.params[3]    = ReadLe32(data + 0x30);
        return res;
    }

    // Format 3: Windows Minidump ("MDMP")
    if (std::memcmp(data, "MDMP", 4) == 0 && size >= 32) {
        res.valid = true;
        res.format = L"Minidump (MDMP)";
        const uint32_t numStreams = ReadLe32(data + 8);
        const uint32_t streamDirRva = ReadLe32(data + 12);
        res.timestamp = ReadLe32(data + 20);

        if (streamDirRva > size || uint64_t(numStreams) * 12ULL > size - streamDirRva) {
            res.valid = false;
            res.error = L"Minidump stream directory is truncated or corrupt.";
            return res;
        }

        for (uint32_t i = 0; i < numStreams && i < 256; ++i) {
            const uint8_t* dir = data + streamDirRva + i * 12;
            const uint32_t streamType = ReadLe32(dir + 0);
            const uint32_t dataSize   = ReadLe32(dir + 4);
            const uint32_t rva        = ReadLe32(dir + 8);
            if (rva > size || dataSize > size - rva) continue;
            const uint8_t* st = data + rva;

            // SystemInfoStream = 7
            if (streamType == 7 && dataSize >= 24) {
                res.arch         = ReadLe16(st + 0);
                res.majorVersion = ReadLe32(st + 8);
                res.minorVersion = ReadLe32(st + 12);
                res.buildNumber  = ReadLe32(st + 16);
            }
            // ExceptionStream = 6 (in kernel minidumps, ExceptionCode = BugCheckCode,
            // ExceptionInformation[0..3] = BugCheck parameters!)
            else if (streamType == 6 && dataSize >= 152) {
                // MINIDUMP_EXCEPTION_STREAM: ThreadId(4), __alignment(4), MINIDUMP_EXCEPTION:
                //   +8: ExceptionCode(4), +12: ExceptionFlags(4), +16: ExceptionRecord(8),
                //   +24: ExceptionAddress(8), +32: NumberParameters(4), +36: pad(4),
                //   +40: ExceptionInformation[15] (15 * 8)
                res.bugCheckCode = ReadLe32(st + 8);
                res.exceptionAddress = ReadLe64(st + 24);
                const uint32_t nParams = std::min<uint32_t>(ReadLe32(st + 32), 4u);
                for (uint32_t p = 0; p < nParams; ++p)
                    res.params[p] = ReadLe64(st + 40 + p * 8);
            }
            // ModuleListStream = 4
            else if (streamType == 4 && dataSize >= 4) {
                const uint32_t modCount = std::min<uint32_t>(ReadLe32(st), 512u);
                // MINIDUMP_MODULE is 108 bytes
                for (uint32_t m = 0; m < modCount; ++m) {
                    const size_t off = 4 + size_t(m) * 108;
                    if (off + 108 > dataSize) break;
                    const uint8_t* me = st + off;
                    DumpModule dm;
                    dm.baseAddr = ReadLe64(me + 0);
                    dm.size     = ReadLe32(me + 8);
                    const uint32_t nameRva = ReadLe32(me + 20);
                    if (nameRva + 4 <= size) {
                        const uint32_t byteLen = ReadLe32(data + nameRva);
                        if (byteLen > 0 && byteLen <= 1024 && nameRva + 4 + byteLen <= size) {
                            const size_t chars = byteLen / 2;
                            dm.name.resize(chars);
                            for (size_t c = 0; c < chars; ++c)
                                dm.name[c] = static_cast<wchar_t>(ReadLe16(data + nameRva + 4 + c * 2));
                        }
                    }
                    res.modules.push_back(std::move(dm));
                }
            }
        }

        // Resolve suspect module from exceptionAddress or parameter addresses
        auto findOwner = [&](uint64_t addr) -> std::wstring {
            if (addr < 0x10000ULL) return L"";
            for (const auto& m : res.modules) {
                if (addr >= m.baseAddr && addr < m.baseAddr + m.size) {
                    const size_t slash = m.name.find_last_of(L"\\/");
                    return (slash == std::wstring::npos) ? m.name : m.name.substr(slash + 1);
                }
            }
            return L"";
        };
        res.suspectModule = findOwner(res.exceptionAddress);
        if (res.suspectModule.empty()) {
            for (int i = 0; i < 4 && res.suspectModule.empty(); ++i)
                res.suspectModule = findOwner(res.params[i]);
        }
        return res;
    }

    res.error = L"Unrecognized dump header (expected MDMP, PAGEDU64, or PAGEDUMP).";
    return res;
}

// ============================================================================
// 7. Locale-Independent BCD Text Parser & Binary Hive Element Decoder
// ============================================================================
struct BcdEntryInfo {
    std::wstring guid;
    std::wstring description;
    std::wstring device;
    std::wstring osDevice;
    std::wstring systemRoot;
    std::wstring path;
    std::wstring safeBoot;
    std::wstring bootMenuPolicy;
    std::wstring nxPolicy;
    std::wstring hypervisorLaunch;
    bool safeBootAltShell = false;
    bool bootLog = false;
    bool testSigning = false;
    bool noIntegrityChecks = false;
    bool sos = false;
    bool isFirmware = false;
};

// Decodes a BCD Registry Hive Element binary value (REG_BINARY / REG_SZ) by element hex ID.
// Element IDs are fixed Windows ABI constants — 100% immune to Windows display language!
inline std::wstring DecodeBcdBinaryElement(uint32_t elemId, const uint8_t* data, size_t len) {
    if (!data || len == 0) return L"";
    const uint32_t format = (elemId >> 24) & 0x0Fu;
    // Format 2 = String (UTF-16LE), Format 5 = Integer (8-byte LE), Format 6 = Boolean (1 byte)
    if (format == 2) {
        size_t chars = len / 2;
        while (chars > 0 && ReadLe16(data + (chars - 1) * 2) == 0) --chars;
        std::wstring out(chars, L'\0');
        for (size_t i = 0; i < chars; ++i) out[i] = static_cast<wchar_t>(ReadLe16(data + i * 2));
        return out;
    }
    if (format == 6) {
        return data[0] ? L"Yes" : L"No";
    }
    if (format == 5 && len >= 8) {
        const uint64_t val = ReadLe64(data);
        if (elemId == 0x25000080u) { // SafeBoot
            if (val == 0) return L"Minimal";
            if (val == 1) return L"Network";
            if (val == 2) return L"DsRepair";
        } else if (elemId == 0x250000C2u) { // BootMenuPolicy
            return val == 0 ? L"Legacy" : L"Standard";
        } else if (elemId == 0x25000020u) { // NX / DEP
            switch (val) {
            case 0: return L"OptIn";
            case 1: return L"OptOut";
            case 2: return L"AlwaysOff";
            case 3: return L"AlwaysOn";
            default: break;
            }
        } else if (elemId == 0x250000F0u) { // HypervisorLaunchType
            return val == 0 ? L"Off" : L"Auto";
        }
        return std::to_wstring(val);
    }
    return L"";
}

// Locale-resilient fallback parser for bcdedit /enum output:
// Groups sections by any line containing a valid {GUID} (or {bootmgr}/{current}/{default})
// regardless of whether the label says "identifier", "Bezeichner", "identificateur", etc.
inline std::vector<BcdEntryInfo> ParseBcdTextResilient(const std::wstring& output) {
    std::vector<BcdEntryInfo> entries;
    size_t pos = 0;
    while (pos < output.size()) {
        const size_t eol = output.find_first_of(L"\r\n", pos);
        const std::wstring line = output.substr(pos, eol == std::wstring::npos ? std::wstring::npos : eol - pos);
        const size_t sep = line.find_first_of(L" \t");
        const size_t valStart = (sep == std::wstring::npos) ? std::wstring::npos : line.find_first_not_of(L" \t", sep);

        if (valStart != std::wstring::npos) {
            const std::wstring key = ToLowerW(line.substr(0, sep));
            const std::wstring val = TrimW(line.substr(valStart));

            const bool isIdKey = (key == L"identifier" || key == L"bezeichner" ||
                                  key == L"identificateur" || key == L"identificador" ||
                                  key == L"identificatore" || key == L"identyfikator");
            const bool valIsKnownId = IsValidGuidW(val) || val == L"{bootmgr}" ||
                                      val == L"{current}" || val == L"{default}" ||
                                      val == L"{fwbootmgr}";

            if ((isIdKey && valIsKnownId) || (valIsKnownId && key.find(L"order") == std::wstring::npos &&
                key != L"default" && key != L"resumeobject" && key != L"inherit" && key != L"toolsdisplayorder" &&
                key != L"bootsequence" && entries.empty())) {
                BcdEntryInfo e;
                e.guid = val;
                entries.push_back(std::move(e));
            } else if (!entries.empty()) {
                auto& cur = entries.back();
                if (key == L"description" || key == L"beschreibung" || key == L"descripción" || key == L"descrizione")
                    cur.description = val;
                else if (key == L"device" || key == L"gerät" || key == L"périphérique" || key == L"dispositivo")
                    cur.device = val;
                else if (key == L"osdevice" || key == L"betriebssystemgerät")
                    cur.osDevice = val;
                else if (key == L"systemroot")
                    cur.systemRoot = val;
                else if (key == L"path" || key == L"pfad" || key == L"chemin" || key == L"ruta")
                    cur.path = val;
                else if (key == L"safeboot")
                    cur.safeBoot = val;
                else if (key == L"safebootalternateshell")
                    cur.safeBootAltShell = (ToLowerW(val) == L"yes" || ToLowerW(val) == L"on");
                else if (key == L"bootmenupolicy")
                    cur.bootMenuPolicy = val;
                else if (key == L"bootlog")
                    cur.bootLog = (ToLowerW(val) == L"yes" || ToLowerW(val) == L"on");
                else if (key == L"testsigning")
                    cur.testSigning = (ToLowerW(val) == L"yes" || ToLowerW(val) == L"on");
                else if (key == L"nointegritychecks")
                    cur.noIntegrityChecks = (ToLowerW(val) == L"yes" || ToLowerW(val) == L"on");
                else if (key == L"sos")
                    cur.sos = (ToLowerW(val) == L"yes" || ToLowerW(val) == L"on");
                else if (key == L"nx")
                    cur.nxPolicy = val;
                else if (key == L"hypervisorlaunchtype")
                    cur.hypervisorLaunch = val;
            }
        }
        if (eol == std::wstring::npos) break;
        pos = output.find_first_not_of(L"\r\n", eol);
    }
    return entries;
}

// ============================================================================
// 8. Write-Ahead Rollback Transaction Journal (SHA-256 Verified)
// ============================================================================
struct JournalRecord {
    std::string id;
    std::string timestamp;
    std::string operation;   // e.g. "bcd_edit", "driver_quarantine", "sector_restore", "gpt_repair"
    std::string state;       // "PENDING", "COMMITTED", "ROLLED_BACK"
    std::string target;      // BCD store path, service name, or disk+LBA
    std::string backupPath;  // persistent backup file path
    std::string backupSha256;
    std::string extraData;   // e.g. original Start value for driver quarantine
    std::string recordSha256;

    std::string CanonicalPayload() const {
        return "id=" + id + "\n"
             + "timestamp=" + timestamp + "\n"
             + "operation=" + operation + "\n"
             + "state=" + state + "\n"
             + "target=" + target + "\n"
             + "backup_path=" + backupPath + "\n"
             + "backup_sha256=" + backupSha256 + "\n"
             + "extra=" + extraData + "\n";
    }

    std::string Serialize() const {
        const std::string payload = CanonicalPayload();
        const std::string mac = Sha256::HashHex(payload);
        return payload + "record_sha256=" + mac + "\n";
    }

    static bool Parse(const std::string& text, JournalRecord& out, bool& integrityOk) {
        out = JournalRecord{};
        integrityOk = false;
        std::istringstream iss(text);
        std::string line;
        while (std::getline(iss, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = line.substr(0, eq);
            const std::string v = line.substr(eq + 1);
            if (k == "id") out.id = v;
            else if (k == "timestamp") out.timestamp = v;
            else if (k == "operation") out.operation = v;
            else if (k == "state") out.state = v;
            else if (k == "target") out.target = v;
            else if (k == "backup_path") out.backupPath = v;
            else if (k == "backup_sha256") out.backupSha256 = v;
            else if (k == "extra") out.extraData = v;
            else if (k == "record_sha256") out.recordSha256 = v;
        }
        if (out.id.empty() || out.operation.empty() || out.state.empty()) return false;
        const std::string expected = Sha256::HashHex(out.CanonicalPayload());
        integrityOk = (!out.recordSha256.empty() && out.recordSha256 == expected);
        return true;
    }
};

// ============================================================================
// 9. Zero-Dependency PE / UEFI Binary Inspector & Universal Boot Builders
// ============================================================================
struct PeInspection {
    bool validPe = false;
    bool isPe64 = false;
    bool isEfiApp = false;
    bool isKernelDriver = false;
    bool hasAuthenticodeTable = false;
    uint16_t machine = 0;     // 0x8664 = x64, 0x014C = x86, 0xAA64 = ARM64
    uint16_t subsystem = 0;   // 10 = EFI_APPLICATION, 11 = EFI_BOOT_DRIVER, 1 = NATIVE
    std::wstring archName;    // L"x64", L"x86/IA32", L"ARM64", L"Unknown"
    std::wstring kindName;    // L"UEFI Application", L"UEFI Driver", L"Kernel Driver", L"Win32 PE"
};

inline PeInspection InspectPeBytes(const uint8_t* data, size_t len) {
    PeInspection out;
    if (!data || len < 0x80) return out;
    if (data[0] != 'M' || data[1] != 'Z') return out;
    const uint32_t peOff = ReadLe32(data + 0x3C);
    if (peOff > len || len - peOff < 24) return out;
    if (std::memcmp(data + peOff, "PE\0\0", 4) != 0) return out;

    const uint8_t* coff = data + peOff + 4;
    out.machine = ReadLe16(coff + 0);
    const uint16_t optSize = ReadLe16(coff + 16);
    if (peOff + 24 + optSize > len || optSize < 96) return out;

    const uint8_t* opt = coff + 20;
    const uint16_t optMagic = ReadLe16(opt + 0);
    if (optMagic != 0x010Bu && optMagic != 0x020Bu) return out; // PE32 or PE32+
    out.validPe = true;
    out.isPe64 = (optMagic == 0x020Bu);
    out.subsystem = ReadLe16(opt + 68);
    out.isEfiApp = (out.subsystem == 10u);
    out.isKernelDriver = (out.subsystem == 1u);

    // Authenticode Certificate Table is DataDirectory[4] (offset 128 in PE32, 144 in PE32+)
    const size_t ddOff = out.isPe64 ? 112u : 96u;
    const size_t secDirOff = ddOff + 4u * 8u;
    if (optSize >= secDirOff + 8u) {
        const uint32_t certOff  = ReadLe32(opt + secDirOff);
        const uint32_t certSize = ReadLe32(opt + secDirOff + 4);
        out.hasAuthenticodeTable = (certOff > 0 && certSize >= 8);
    }

    switch (out.machine) {
    case 0x8664u: out.archName = L"x64"; break;
    case 0x014Cu: out.archName = L"x86/IA32"; break;
    case 0xAA64u: out.archName = L"ARM64"; break;
    default:      out.archName = L"Unknown"; break;
    }

    switch (out.subsystem) {
    case 10u: out.kindName = L"UEFI Application"; break;
    case 11u: out.kindName = L"UEFI Boot Driver"; break;
    case 12u: out.kindName = L"UEFI Runtime Driver"; break;
    case 1u:  out.kindName = L"Native / Kernel"; break;
    default:  out.kindName = L"Win32 PE"; break;
    }
    return out;
}

// Identifies common OS & third-party UEFI bootloaders / EFISTUB kernels from path
inline std::wstring IdentifyEfiBootloader(const std::wstring& fullPath) {
    const std::wstring low = ToLowerW(fullPath);
    if (low.find(L"bootmgfw.efi") != std::wstring::npos) return L"Windows Boot Manager";
    if (low.find(L"grubx64.efi") != std::wstring::npos || low.find(L"grubia32.efi") != std::wstring::npos ||
        low.find(L"grubaa64.efi") != std::wstring::npos) {
        if (low.find(L"\\ubuntu\\") != std::wstring::npos) return L"Ubuntu Linux (GRUB2)";
        if (low.find(L"\\debian\\") != std::wstring::npos) return L"Debian Linux (GRUB2)";
        if (low.find(L"\\fedora\\") != std::wstring::npos) return L"Fedora Linux (GRUB2)";
        if (low.find(L"\\arch\\")   != std::wstring::npos) return L"Arch Linux (GRUB2)";
        if (low.find(L"\\opensuse") != std::wstring::npos) return L"openSUSE Linux (GRUB2)";
        if (low.find(L"\\kali\\")   != std::wstring::npos) return L"Kali Linux (GRUB2)";
        if (low.find(L"\\manjaro\\")!= std::wstring::npos) return L"Manjaro Linux (GRUB2)";
        return L"Linux (GRUB2)";
    }
    if (low.find(L"shimx64.efi") != std::wstring::npos || low.find(L"shimia32.efi") != std::wstring::npos)
        return L"Linux Secure-Boot Shim";
    if (low.find(L"systemd-boot") != std::wstring::npos) return L"Linux (systemd-boot)";
    if (low.find(L"refind") != std::wstring::npos)       return L"rEFInd Boot Manager";
    if (low.find(L"opencore.efi") != std::wstring::npos) return L"OpenCore Bootloader";
    if (low.find(L"cloverx64.efi") != std::wstring::npos || low.find(L"cloveria32.efi") != std::wstring::npos)
        return L"Clover EFI Bootloader";
    if (low.find(L"ventoy") != std::wstring::npos)       return L"Ventoy Multi-ISO Loader";
    if (low.find(L"freebsd") != std::wstring::npos || low.find(L"\\loader.efi") != std::wstring::npos)
        return L"FreeBSD UEFI Loader";
    if (low.find(L"vmlinuz") != std::wstring::npos || low.find(L"bzimage") != std::wstring::npos)
        return L"Linux EFISTUB Kernel";
    if (low.find(L"shell") != std::wstring::npos && low.find(L".efi") != std::wstring::npos)
        return L"UEFI Interactive Shell";
    if (low.find(L"memtest") != std::wstring::npos)      return L"MemTest86 UEFI";
    if (low.find(L"ipxe") != std::wstring::npos)         return L"iPXE Network Bootloader";
    if (low.find(L"bootx64.efi") != std::wstring::npos || low.find(L"bootia32.efi") != std::wstring::npos)
        return L"UEFI Fallback Bootloader";
    return L"Custom UEFI Application";
}

struct UnrestrictedBootOptions {
    bool noIntegrityChecks = true;    // bcdedit /set <id> nointegritychecks on
    bool testSigning = true;          // bcdedit /set <id> testsigning on
    bool disableHypervisor = true;    // bcdedit /set <id> hypervisorlaunchtype off (REQUIRED to prevent Win10/11 HVCI override!)
    bool enableKernelDebug = true;    // bcdedit /set <id> debug on (REQUIRED for Win10/11 ci.dll to honor nointegritychecks!)
    bool disableIntegrityOpt = true;  // bcdedit /set <id> loadoptions DISABLE_INTEGRITY_CHECKS (legacy Win7/8 compat)
    bool ignoreAllFailures = true;    // bcdedit /set <id> bootstatuspolicy IgnoreAllFailures
    bool disableRecoveryLoop = false; // bcdedit /set <id> recoveryenabled No
    bool showDriversSos = false;      // bcdedit /set <id> sos on
    bool oneShotWatchdog = false;     // bcdedit /bootsequence <id>
};

// Generates deterministic, safely-quoted bcdedit argument sequences for relaxing
// Windows 10/11 boot integrity & driver signature checks on a specific cloned loader GUID.
inline std::vector<std::wstring> BuildUnrestrictedBcdArgs(const std::wstring& loaderGuid,
                                                          const UnrestrictedBootOptions& opt) {
    std::vector<std::wstring> cmds;
    if (!IsValidGuidW(loaderGuid)) return cmds;
    const std::wstring set = L"/set " + loaderGuid + L" ";
    if (opt.disableHypervisor)   cmds.push_back(set + L"hypervisorlaunchtype off");
    if (opt.noIntegrityChecks)   cmds.push_back(set + L"nointegritychecks on");
    if (opt.testSigning)         cmds.push_back(set + L"testsigning on");
    if (opt.enableKernelDebug)   cmds.push_back(set + L"debug on");
    if (opt.disableIntegrityOpt) cmds.push_back(set + L"loadoptions DISABLE_INTEGRITY_CHECKS");
    if (opt.ignoreAllFailures)   cmds.push_back(set + L"bootstatuspolicy IgnoreAllFailures");
    if (opt.disableRecoveryLoop) cmds.push_back(set + L"recoveryenabled No");
    if (opt.showDriversSos)      cmds.push_back(set + L"sos on");
    cmds.push_back(L"/displayorder " + loaderGuid + L" /addlast");
    if (opt.oneShotWatchdog)     cmds.push_back(L"/bootsequence " + loaderGuid);
    return cmds;
}

// Evaluates the 6 Windows 10/11 blockers that cause 'bcdedit /set nointegritychecks on'
// to fail or be silently ignored by winload.efi / ci.dll / HVCI.
struct Win1011DseState {
    bool secureBootOn = false;
    bool hvciEnabled = false;
    bool hvciUefiLocked = false;
    bool vbsEnabled = false;
    bool vulnBlocklistOn = false;
    int activeCiPolicies = 0;
};

struct Win1011DseDiagnosis {
    bool persistentAllowed = true;
    std::vector<std::wstring> blockers;
    std::vector<std::wstring> fixes;
};

inline Win1011DseDiagnosis EvaluateWin1011DseState(const Win1011DseState& st) {
    Win1011DseDiagnosis d;
    if (st.secureBootOn) {
        d.persistentAllowed = false;
        d.blockers.push_back(L"[BLOCKER] UEFI Secure Boot is ON: Windows protects testsigning, nointegritychecks & debug via Secure Boot policy.");
        d.fixes.push_back(L"Option A (Works WITH Secure Boot ON): Click 'F7 One-Time DSE Boot' to disable Driver Signature Enforcement for 1 boot.");
        d.fixes.push_back(L"Option B (Persistent): Restart into UEFI Setup, disable Secure Boot, then re-run 'Clone Unrestricted Windows Entry'.");
    }
    if (st.hvciEnabled || st.vbsEnabled) {
        d.blockers.push_back(st.hvciUefiLocked
            ? L"[BLOCKER] HVCI (Memory Integrity) is ON with UEFI Lock: Hypervisor enforces kernel signatures independently of BCD."
            : L"[BLOCKER] HVCI (Memory Integrity) / VBS is ON: Hypervisor overrides BCD nointegritychecks & blocks unsigned/legacy drivers.");
        d.fixes.push_back(L"Click 'Disable HVCI & Driver Blocklist' + ensure hypervisorlaunchtype=off on the cloned boot entry.");
    }
    if (st.vulnBlocklistOn) {
        d.blockers.push_back(L"[BLOCKER] Microsoft Vulnerable Driver Blocklist is ON: blocks older/unapproved .sys drivers (Code 39 / Code 1275).");
        d.fixes.push_back(L"Click 'Disable HVCI & Driver Blocklist' (sets VulnerableDriverBlocklistEnable=0 with rollback journal).");
    }
    if (st.activeCiPolicies > 0) {
        d.blockers.push_back(L"[BLOCKER] Found " + std::to_wstring(st.activeCiPolicies) +
                             L" active WDAC Code Integrity policy file(s) in ESP\\EFI\\Microsoft\\Boot\\CiPolicies\\Active\\.");
        d.fixes.push_back(L"Back up or remove custom .cip policies from the ESP if WDAC is rejecting local drivers.");
    }
    d.fixes.push_back(L"Note: Windows 10/11 ci.dll ignores bare 'nointegritychecks on' alone — use 'Clone Unrestricted Entry' (sets hypervisorlaunchtype=off + debug=on + testsigning=on + nointegritychecks=on) OR 'Self-Sign Driver (.sys)' for persistent Test Mode loading.");
    return d;
}

// Builds bcdedit arguments to register ANY UEFI .efi application or Linux EFISTUB kernel
// under UEFI firmware ({fwbootmgr}) with optional loadoptions and 1-shot bootsequence.
inline std::vector<std::wstring> BuildUniversalEfiArgs(const std::wstring& entryGuid,
                                                       const std::wstring& driveColon,
                                                       const std::wstring& relativeEfiPath,
                                                       const std::wstring& loadOptions = L"",
                                                       bool bootOnce = false) {
    std::vector<std::wstring> cmds;
    if (!IsValidGuidW(entryGuid) || driveColon.size() != 2 || driveColon[1] != L':' || relativeEfiPath.empty())
        return cmds;
    std::wstring rel = relativeEfiPath;
    if (rel.front() != L'\\') rel.insert(rel.begin(), L'\\');
    const std::wstring qPath = QuoteCommandArgW(rel);
    if (qPath.empty()) return cmds;

    const std::wstring set = L"/set " + entryGuid + L" ";
    cmds.push_back(set + L"device partition=" + driveColon);
    cmds.push_back(set + L"path " + qPath);
    if (!loadOptions.empty()) {
        const std::wstring qOpts = QuoteCommandArgW(loadOptions);
        if (!qOpts.empty()) cmds.push_back(set + L"loadoptions " + qOpts);
    }
    cmds.push_back(L"/set {fwbootmgr} displayorder " + entryGuid + L" /addlast");
    if (bootOnce) cmds.push_back(L"/set {fwbootmgr} bootsequence " + entryGuid);
    return cmds;
}

// Builds bcdedit arguments for a standalone native-boot VHD/VHDX osloader (no template required!)
inline std::vector<std::wstring> BuildStandaloneVhdxArgs(const std::wstring& loaderGuid,
                                                         const std::wstring& title,
                                                         const std::wstring& fullVhdxPath,
                                                         bool uefi,
                                                         bool disregardIntegrity = false,
                                                         bool bootOnce = false) {
    std::vector<std::wstring> cmds;
    if (!IsValidGuidW(loaderGuid) || fullVhdxPath.size() < 5 || fullVhdxPath[1] != L':' || fullVhdxPath[2] != L'\\')
        return cmds;
    const std::wstring qTitle = QuoteCommandArgW(title);
    const std::wstring vhdSpec = L"vhd=[" + fullVhdxPath.substr(0, 2) + L"]" + fullVhdxPath.substr(2);
    const std::wstring qVhd = QuoteCommandArgW(vhdSpec);
    if (qTitle.empty() || qVhd.empty()) return cmds;

    cmds.push_back(L"/create " + loaderGuid + L" /d " + qTitle + L" /application osloader");
    const std::wstring set = L"/set " + loaderGuid + L" ";
    cmds.push_back(set + L"device " + qVhd);
    cmds.push_back(set + L"osdevice " + qVhd);
    cmds.push_back(set + L"systemroot \\Windows");
    cmds.push_back(set + L"path " + (uefi ? L"\\Windows\\System32\\winload.efi" : L"\\Windows\\System32\\winload.exe"));
    cmds.push_back(set + L"detecthal yes");
    if (disregardIntegrity) {
        cmds.push_back(set + L"hypervisorlaunchtype off");
        cmds.push_back(set + L"nointegritychecks on");
        cmds.push_back(set + L"testsigning on");
        cmds.push_back(set + L"debug on");
        cmds.push_back(set + L"loadoptions DISABLE_INTEGRITY_CHECKS");
        cmds.push_back(set + L"bootstatuspolicy IgnoreAllFailures");
    }
    cmds.push_back(L"/displayorder " + loaderGuid + L" /addlast");
    if (bootOnce) cmds.push_back(L"/bootsequence " + loaderGuid);
    return cmds;
}

// Builds bcdedit arguments for Legacy BIOS / CSM real-mode chainloading (Windows XP ntldr,
// GRUB4DOS grldr.mbr, Linux VBR .bin, FreeDOS bootsector).
inline std::vector<std::wstring> BuildLegacyChainloadArgs(const std::wstring& entryGuid,
                                                          const std::wstring& title,
                                                          const std::wstring& driveColon,
                                                          const std::wstring& relativeSectorPath,
                                                          bool isNtldr = false,
                                                          bool bootOnce = false) {
    std::vector<std::wstring> cmds;
    if (!IsValidGuidW(entryGuid) || driveColon.size() != 2 || driveColon[1] != L':' || relativeSectorPath.empty())
        return cmds;
    std::wstring rel = relativeSectorPath;
    if (rel.front() != L'\\') rel.insert(rel.begin(), L'\\');
    const std::wstring qTitle = QuoteCommandArgW(title);
    const std::wstring qPath  = QuoteCommandArgW(rel);
    if (qTitle.empty() || qPath.empty()) return cmds;

    const std::wstring appType = isNtldr ? L"ntldr" : L"bootsector";
    cmds.push_back(L"/create " + entryGuid + L" /d " + qTitle + L" /application " + appType);
    const std::wstring set = L"/set " + entryGuid + L" ";
    cmds.push_back(set + L"device partition=" + driveColon);
    cmds.push_back(set + L"path " + qPath);
    cmds.push_back(L"/displayorder " + entryGuid + L" /addlast");
    if (bootOnce) cmds.push_back(L"/bootsequence " + entryGuid);
    return cmds;
}

} // namespace starboot
