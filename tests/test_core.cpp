// Native unit test suite for StarBoot CoreUtils.hpp
// Compiles and runs on both Linux (g++ -std=c++17) and Windows (MinGW-w64 / MSVC).

#include "../CoreUtils.hpp"
#include "../Version.h"
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using namespace starboot;

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond, msg) do { \
    if (cond) { ++g_passed; } \
    else { ++g_failed; std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " — " << (msg) << "\n"; } \
} while (0)

static void TestSha256() {
    CHECK(Sha256::HashHex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
          "SHA-256 empty string");
    CHECK(Sha256::HashHex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "SHA-256 'abc'");
    CHECK(Sha256::HashHex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
          "SHA-256 2-block NIST vector");
    // Incremental multi-chunk test
    Sha256 ctx;
    const std::string s = "StarBoot v2.0.0 Bulletproof Resilience Engine";
    ctx.Update(s.data(), 10);
    ctx.Update(s.data() + 10, s.size() - 10);
    CHECK(Sha256::ToHex(ctx.Final()) == Sha256::HashHex(s), "SHA-256 incremental equals one-shot");
}

static void TestCrc32() {
    const char* vec = "123456789";
    CHECK(Crc32(vec, 9) == 0xCBF43926u, "CRC32 IEEE 802.3 standard vector");
    CHECK(Crc32("", 0) == 0x00000000u, "CRC32 empty buffer");
}

static void TestGuidAndQuoting() {
    CHECK(IsValidGuidW(L"{12345678-9abc-def0-1234-56789abcdef0}"), "Valid lowercase GUID");
    CHECK(IsValidGuidW(L"{A1B2C3D4-E5F6-0123-4567-89ABCDEF0123}"), "Valid uppercase GUID");
    CHECK(!IsValidGuidW(L"{12345678-9abc-def0-1234-56789abcdefg}"), "Invalid hex char in GUID");
    CHECK(!IsValidGuidW(L"12345678-9abc-def0-1234-56789abcdef0"), "Missing braces");
    CHECK(ExtractFirstGuidW(L"The entry was successfully copied to {aa11bb22-cc33-dd44-ee55-ff6677889900}.") ==
          L"{aa11bb22-cc33-dd44-ee55-ff6677889900}", "Extract GUID from localized/English text");

    CHECK(QuoteCommandArgW(L"C:\\My Folder\\boot.wim") == L"\"C:\\My Folder\\boot.wim\"", "Quote normal path");
    CHECK(QuoteCommandArgW(L"C:\\") == L"\"C:\\\\\"", "Escape trailing backslash");
    CHECK(QuoteCommandArgW(L"bad\"arg").empty(), "Reject embedded quotes");
    CHECK(ToExtendedPathW(L"C:\\Very\\Long\\Path") == L"\\\\?\\C:\\Very\\Long\\Path", "Extended local path");
    CHECK(ToExtendedPathW(L"\\\\server\\share\\file") == L"\\\\?\\UNC\\server\\share\\file", "Extended UNC path");
    CHECK(ToExtendedPathW(L"\\\\?\\C:\\Already") == L"\\\\?\\C:\\Already", "Already extended path preserved");
}

static void TestBitLockerAndMbr() {
    uint8_t sec[512] = {};
    sec[510] = 0x55; sec[511] = 0xAA;
    std::memcpy(sec + 3, "-FVE-FS-", 8);
    CHECK(IsBitLockerBootSector(sec, sizeof(sec)), "Detect BitLocker -FVE-FS- boot sector");

    std::memcpy(sec + 3, "NTFS    ", 8);
    CHECK(!IsBitLockerBootSector(sec, sizeof(sec)), "Non-BitLocker NTFS boot sector");

    // Protective GPT MBR
    WriteLe32(sec + 440, 0x11223344u);
    sec[446 + 4] = 0xEE;
    WriteLe32(sec + 446 + 8, 1);
    WriteLe32(sec + 446 + 12, 0xFFFFFFFFu);
    auto mbr = ParseMbrSector(sec, sizeof(sec));
    CHECK(mbr.validSignature, "MBR signature 55AA");
    CHECK(mbr.isProtectiveGpt, "MBR protective GPT detected");
    CHECK(mbr.diskSignature == 0x11223344u, "MBR disk signature");
}

static void TestGptAuditAndMirrorRepair() {
    // Build a valid 4Kn (4096-byte sector) GPT primary + backup pair
    const size_t sectorSize = 4096;
    const uint32_t numEntries = 128;
    const uint32_t entrySize = 128;
    std::vector<uint8_t> entries(numEntries * entrySize, 0);
    // Fake EFI System Partition entry at index 0
    entries[0] = 0x28; entries[1] = 0x73; entries[2] = 0x2a; entries[3] = 0xc1;
    WriteLe64(entries.data() + 32, 34);
    WriteLe64(entries.data() + 40, 262144);
    const uint32_t entriesCrc = Crc32(entries.data(), entries.size());

    auto makeHdr = [&](uint64_t myLba, uint64_t altLba, uint64_t entLba) {
        std::vector<uint8_t> hdr(sectorSize, 0);
        std::memcpy(hdr.data(), "EFI PART", 8);
        WriteLe32(hdr.data() + 8, 0x00010000u);
        WriteLe32(hdr.data() + 12, 92u);
        WriteLe64(hdr.data() + 24, myLba);
        WriteLe64(hdr.data() + 32, altLba);
        WriteLe64(hdr.data() + 40, 6);
        WriteLe64(hdr.data() + 48, 1000000);
        hdr[56] = 0xAA; hdr[57] = 0xBB; // disk GUID bytes
        WriteLe64(hdr.data() + 72, entLba);
        WriteLe32(hdr.data() + 80, numEntries);
        WriteLe32(hdr.data() + 84, entrySize);
        WriteLe32(hdr.data() + 88, entriesCrc);
        WriteLe32(hdr.data() + 16, Crc32(hdr.data(), 92));
        return hdr;
    };

    auto pri = makeHdr(1, 1000005, 2);
    auto bak = makeHdr(1000005, 1, 1000001);

    auto healthy = AuditGptPair(pri.data(), entries.data(), entries.size(),
                                bak.data(), entries.data(), entries.size(), sectorSize);
    CHECK(healthy.action == GptRepairAction::Healthy, "Healthy 4Kn GPT pair passes CRC32 audit");
    CHECK(healthy.tablesMatch && healthy.guidsMatch, "Primary and backup GPT tables match");

    // Corrupt primary header CRC -> must recommend RepairPrimaryFromBackup
    auto badPri = pri;
    badPri[25] ^= 0xFF;
    auto damaged = AuditGptPair(badPri.data(), entries.data(), entries.size(),
                                bak.data(), entries.data(), entries.size(), sectorSize);
    CHECK(damaged.action == GptRepairAction::RepairPrimaryFromBackup, "Corrupt primary GPT triggers backup recovery");

    // Reconstruct primary header from backup and re-audit
    auto rebuiltPri = BuildMirroredGptHeader(bak.data(), sectorSize, 1, 1000005, 2);
    auto repaired = AuditGptPair(rebuiltPri.data(), entries.data(), entries.size(),
                                 bak.data(), entries.data(), entries.size(), sectorSize);
    CHECK(repaired.action == GptRepairAction::Healthy, "Rebuilt mirrored primary GPT passes full CRC32 verification");
}

static void TestCrashDumpParser() {
    // 1. Synthetic PAGEDU64 kernel dump header
    std::vector<uint8_t> kd(256, 0);
    std::memcpy(kd.data(), "PAGEDU64", 8);
    WriteLe32(kd.data() + 0x08, 15);
    WriteLe32(kd.data() + 0x0C, 26100); // Windows 11 24H2 build
    WriteLe32(kd.data() + 0x38, 0x0000007Bu);
    WriteLe64(kd.data() + 0x40, 0xFFFFF80012340000ULL);
    auto r1 = ParseCrashDumpBytes(kd.data(), kd.size());
    CHECK(r1.valid && r1.bugCheckCode == 0x7Bu && r1.buildNumber == 26100, "PAGEDU64 0x7B kernel dump parsed");
    CHECK(LookupBugCheck(r1.bugCheckCode) != nullptr, "0x7B advice found in DB");

    // 2. Synthetic MDMP Minidump with SystemInfo, ExceptionStream, and ModuleListStream
    std::vector<uint8_t> md(1024, 0);
    std::memcpy(md.data(), "MDMP", 4);
    WriteLe32(md.data() + 8, 3);    // 3 streams
    WriteLe32(md.data() + 12, 32);  // directory at offset 32
    WriteLe32(md.data() + 20, 1735000000u);

    // Dir[0]: SystemInfo (type 7) at 128, size 56
    WriteLe32(md.data() + 32 + 0, 7); WriteLe32(md.data() + 32 + 4, 56); WriteLe32(md.data() + 32 + 8, 128);
    // Dir[1]: ExceptionStream (type 6) at 200, size 168
    WriteLe32(md.data() + 44 + 0, 6); WriteLe32(md.data() + 44 + 4, 168); WriteLe32(md.data() + 44 + 8, 200);
    // Dir[2]: ModuleListStream (type 4) at 400, size 4 + 108
    WriteLe32(md.data() + 56 + 0, 4); WriteLe32(md.data() + 56 + 4, 112); WriteLe32(md.data() + 56 + 8, 400);

    // SystemInfo
    md[128] = 9; // x64
    WriteLe32(md.data() + 128 + 8, 10);
    WriteLe32(md.data() + 128 + 16, 22631);

    // ExceptionStream: BugCheck 0xD1 inside badfilter.sys (0xFFFFF80100001234)
    WriteLe32(md.data() + 200 + 8, 0x000000D1u);
    WriteLe64(md.data() + 200 + 24, 0xFFFFF80100001234ULL);
    WriteLe32(md.data() + 200 + 32, 2);
    WriteLe64(md.data() + 200 + 40, 0x0000000000000008ULL);
    WriteLe64(md.data() + 200 + 48, 0x0000000000000002ULL);

    // ModuleListStream: 1 module at base 0xFFFFF80100000000 size 0x20000
    WriteLe32(md.data() + 400, 1);
    WriteLe64(md.data() + 404 + 0, 0xFFFFF80100000000ULL);
    WriteLe32(md.data() + 404 + 8, 0x20000u);
    WriteLe32(md.data() + 404 + 20, 600); // nameRva

    // MINIDUMP_STRING at 600: "\\SystemRoot\\System32\\drivers\\badfilter.sys"
    const std::wstring modName = L"\\SystemRoot\\System32\\drivers\\badfilter.sys";
    WriteLe32(md.data() + 600, static_cast<uint32_t>(modName.size() * 2));
    for (size_t i = 0; i < modName.size(); ++i) {
        md[604 + i * 2] = uint8_t(modName[i] & 0xFF);
        md[604 + i * 2 + 1] = uint8_t((modName[i] >> 8) & 0xFF);
    }

    auto r2 = ParseCrashDumpBytes(md.data(), md.size());
    CHECK(r2.valid, "MDMP minidump valid");
    CHECK(r2.bugCheckCode == 0xD1u, "MDMP BugCheck 0xD1 extracted");
    CHECK(r2.buildNumber == 22631, "MDMP OS build 22631 extracted");
    CHECK(r2.suspectModule == L"badfilter.sys", "MDMP faulting module resolved to badfilter.sys");

    // 3. Stop-code text parsing
    CHECK(ParseStopCodeText(L"INACCESSIBLE_BOOT_DEVICE") == 0x7Bu, "Parse stop code symbol");
    CHECK(ParseStopCodeText(L"0x000000ef") == 0xEFu, "Parse hex stop code");
    CHECK(ParseStopCodeText(L"c000021a") == 0xC000021Au, "Parse NTSTATUS stop code");
}

static void TestBcdDecodersAndLocalizedParser() {
    // Binary BCD element decoding (100% locale-independent)
    const uint8_t one = 1;
    CHECK(DecodeBcdBinaryElement(0x16000049u, &one, 1) == L"Yes", "Binary BCD testsigning boolean");
    uint8_t u64[8] = {};
    WriteLe64(u64, 1);
    CHECK(DecodeBcdBinaryElement(0x25000080u, u64, 8) == L"Network", "Binary BCD SafeBoot=Network");
    WriteLe64(u64, 0);
    CHECK(DecodeBcdBinaryElement(0x250000C2u, u64, 8) == L"Legacy", "Binary BCD BootMenuPolicy=Legacy");

    // Localized German bcdedit output test
    const std::wstring germanOut =
        L"Windows-Startladeprogramm\r\n"
        L"-------------------------\r\n"
        L"Bezeichner              {11111111-2222-3333-4444-555555555555}\r\n"
        L"Ger\u00e4t                   partition=C:\r\n"
        L"Pfad                    \\WINDOWS\\system32\\winload.efi\r\n"
        L"Beschreibung            Windows 11 Pro\r\n"
        L"osdevice                partition=C:\r\n"
        L"systemroot              \\WINDOWS\r\n"
        L"testsigning             Yes\r\n";
    auto entries = ParseBcdTextResilient(germanOut);
    CHECK(entries.size() == 1, "German bcdedit output parsed");
    CHECK(!entries.empty() && entries[0].guid == L"{11111111-2222-3333-4444-555555555555}", "German GUID parsed");
    CHECK(!entries.empty() && entries[0].description == L"Windows 11 Pro", "German description parsed");
    CHECK(!entries.empty() && entries[0].testSigning, "TestSigning flag parsed");
}

static void TestWriteAheadJournal() {
    JournalRecord rec;
    rec.id = "tx-001";
    rec.timestamp = "2026-12-26T18:20:00";
    rec.operation = "driver_quarantine";
    rec.state = "PENDING";
    rec.target = "C:\\Windows|badfilter";
    rec.backupPath = "S:\\EFI\\StarBoot\\journal\\tx-001.bak";
    rec.backupSha256 = Sha256::HashHex("sample-backup");
    rec.extraData = "orig_start=3";

    const std::string serialized = rec.Serialize();
    JournalRecord parsed;
    bool integrityOk = false;
    CHECK(JournalRecord::Parse(serialized, parsed, integrityOk), "Journal parses cleanly");
    CHECK(integrityOk, "Journal SHA-256 self-integrity check passes");
    CHECK(parsed.id == rec.id && parsed.state == "PENDING" && parsed.extraData == "orig_start=3",
          "Journal fields round-trip accurately");

    // Tamper detection
    std::string tampered = serialized;
    const size_t pos = tampered.find("PENDING");
    if (pos != std::string::npos) tampered.replace(pos, 7, "COMMITT");
    JournalRecord parsedBad;
    bool badIntegrity = true;
    CHECK(JournalRecord::Parse(tampered, parsedBad, badIntegrity) && !badIntegrity,
          "Tampered journal record detected by SHA-256");
}

static void TestPeInspectorAndUniversalBoot() {
    // 1. Synthetic PE32+ x64 UEFI Application (subsystem 10) with Authenticode security dir
    std::vector<uint8_t> efi(512, 0);
    efi[0] = 'M'; efi[1] = 'Z';
    WriteLe32(efi.data() + 0x3C, 0x80);
    std::memcpy(efi.data() + 0x80, "PE\0\0", 4);
    // COFF: machine = 0x8664, SizeOfOptionalHeader = 240
    efi[0x84] = 0x64; efi[0x85] = 0x86;
    efi[0x84 + 16] = 240; efi[0x84 + 17] = 0;
    // Optional Header PE32+ (0x020B), Subsystem = 10 (EFI_APPLICATION) at +68
    uint8_t* opt = efi.data() + 0x84 + 20;
    opt[0] = 0x0B; opt[1] = 0x02;
    opt[68] = 10; opt[69] = 0;
    // DataDirectory[4] (Certificate Table) at opt + 112 + 32 = opt + 144
    WriteLe32(opt + 144, 0x1000);
    WriteLe32(opt + 148, 0x0800);

    auto pe = InspectPeBytes(efi.data(), efi.size());
    CHECK(pe.validPe && pe.isPe64 && pe.isEfiApp, "Synthetic x64 UEFI PE32+ parsed cleanly");
    CHECK(pe.archName == L"x64" && pe.hasAuthenticodeTable, "x64 arch & Authenticode table detected");

    // Unsigned ARM64 EFI app (zero security directory)
    efi[0x84] = 0x64; efi[0x85] = 0xAA;
    WriteLe32(opt + 144, 0); WriteLe32(opt + 148, 0);
    auto peArm = InspectPeBytes(efi.data(), efi.size());
    CHECK(peArm.validPe && peArm.archName == L"ARM64" && !peArm.hasAuthenticodeTable, "Unsigned ARM64 EFI detected");

    // 2. Bootloader identification
    CHECK(IdentifyEfiBootloader(L"S:\\EFI\\ubuntu\\grubx64.efi") == L"Ubuntu Linux (GRUB2)", "Identify Ubuntu GRUB2");
    CHECK(IdentifyEfiBootloader(L"S:\\EFI\\systemd\\systemd-bootx64.efi") == L"Linux (systemd-boot)", "Identify systemd-boot");
    CHECK(IdentifyEfiBootloader(L"S:\\EFI\\OC\\OpenCore.efi") == L"OpenCore Bootloader", "Identify OpenCore");
    CHECK(IdentifyEfiBootloader(L"S:\\EFI\\refind\\refind_x64.efi") == L"rEFInd Boot Manager", "Identify rEFInd");
    CHECK(IdentifyEfiBootloader(L"S:\\EFI\\Linux\\vmlinuz-linux.efi") == L"Linux EFISTUB Kernel", "Identify EFISTUB kernel");
    CHECK(IdentifyEfiBootloader(L"S:\\EFI\\ventoy\\ventoyx64.efi") == L"Ventoy Multi-ISO Loader", "Identify Ventoy");

    // 3. Unrestricted Win10/11 (Disregard Integrity/Signature Checks) BCD builder
    const std::wstring g = L"{11111111-2222-3333-4444-555555555555}";
    UnrestrictedBootOptions uopt;
    uopt.disableRecoveryLoop = true;
    uopt.oneShotWatchdog = true;
    auto ucmds = BuildUnrestrictedBcdArgs(g, uopt);
    CHECK(ucmds.size() == 9, "Win10/11 Unrestricted BCD builder produces 9 commands");
    CHECK(ucmds[0].find(L"hypervisorlaunchtype off") != std::wstring::npos, "Includes hypervisorlaunchtype off (disables HVCI override)");
    CHECK(ucmds[1].find(L"nointegritychecks on") != std::wstring::npos, "Includes nointegritychecks on");
    CHECK(ucmds[2].find(L"testsigning on") != std::wstring::npos, "Includes testsigning on");
    CHECK(ucmds[3].find(L"debug on") != std::wstring::npos, "Includes debug on (required for Win10/11 ci.dll)");
    CHECK(ucmds[4].find(L"DISABLE_INTEGRITY_CHECKS") != std::wstring::npos, "Includes DISABLE_INTEGRITY_CHECKS");
    CHECK(ucmds[5].find(L"IgnoreAllFailures") != std::wstring::npos, "Includes IgnoreAllFailures");
    CHECK(ucmds[8].find(L"/bootsequence") != std::wstring::npos, "Includes 1-shot bootsequence watchdog");

    // 3b. Win10/11 DSE Blocker Evaluator
    Win1011DseState blocked;
    blocked.secureBootOn = true;
    blocked.hvciEnabled = true;
    blocked.vulnBlocklistOn = true;
    blocked.activeCiPolicies = 2;
    auto diag = EvaluateWin1011DseState(blocked);
    CHECK(!diag.persistentAllowed, "Secure Boot ON flags persistent BCD flags as blocked");
    CHECK(diag.blockers.size() == 4, "All 4 Win10/11 blockers reported cleanly");
    CHECK(diag.fixes.size() >= 5, "Actionable Win10/11 fixes suggested");

    Win1011DseState ready;
    auto diagOk = EvaluateWin1011DseState(ready);
    CHECK(diagOk.persistentAllowed && diagOk.blockers.empty(), "Clean system reports zero DSE blockers");

    // 4. Universal EFI + Linux EFISTUB command builder
    auto ecmds = BuildUniversalEfiArgs(g, L"S:", L"\\EFI\\Linux\\vmlinuz.efi", L"root=UUID=1234 ro initrd=\\initramfs.img", true);
    CHECK(ecmds.size() == 5, "Universal EFI EFISTUB builder emits 5 commands");
    CHECK(ecmds[2].find(L"loadoptions") != std::wstring::npos, "EFISTUB kernel loadoptions quoted");
    CHECK(ecmds[4].find(L"{fwbootmgr} bootsequence") != std::wstring::npos, "UEFI BootNext bootsequence emitted");

    // 5. Standalone VHDX & Legacy BIOS chainloader builders
    auto vcmds = BuildStandaloneVhdxArgs(g, L"Windows 11 VHDX", L"D:\\VMs\\Win11.vhdx", true, true, false);
    CHECK(vcmds.size() == 13, "Standalone unrestricted Win10/11 VHDX emits 13 commands");
    CHECK(vcmds[1].find(L"vhd=[D:]\\VMs\\Win11.vhdx") != std::wstring::npos, "VHDX device syntax valid");

    auto lcmds = BuildLegacyChainloadArgs(g, L"GRUB4DOS / ISO Loader", L"C:", L"\\grldr.mbr", false, true);
    CHECK(lcmds.size() == 5, "Legacy bootsector chainloader emits 5 commands");
    CHECK(lcmds[0].find(L"/application bootsector") != std::wstring::npos, "Uses /application bootsector");
}

int main() {
    std::printf("StarBoot v%s Core Resilience Unit Tests\n", STARBOOT_VERSION_STR);
    TestSha256();
    TestCrc32();
    TestGuidAndQuoting();
    TestBitLockerAndMbr();
    TestGptAuditAndMirrorRepair();
    TestCrashDumpParser();
    TestBcdDecodersAndLocalizedParser();
    TestWriteAheadJournal();
    TestPeInspectorAndUniversalBoot();
    std::printf("Results: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
