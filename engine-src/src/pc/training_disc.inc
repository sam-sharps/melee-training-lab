// Called only by the embedded Windows launcher. Explicit disc verification
// still reads the entire image. Hold a read-only lease through game startup.
#if defined(_WIN32) && MELEE_STAGE_BUILDER_MOD
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdlib>
#include <cstdio>

namespace launcher {
namespace {
struct TrainingFileHandle {
    HANDLE value = INVALID_HANDLE_VALUE;
    ~TrainingFileHandle() {
        if (value != INVALID_HANDLE_VALUE) CloseHandle(value);
    }
};
TrainingFileHandle training_disc_lease;

bool verified_training_disc(const std::string& path, Verification& result) {
    const auto* cache_root = _wgetenv(L"LOCALAPPDATA");
    if (!std::getenv("MELEE_LAB_EMBEDDED") || !cache_root) return false;
    std::error_code ec;
    const auto file = std::filesystem::absolute(std::filesystem::u8path(path), ec);
    if (ec || file.extension() != L".iso" || GetDriveTypeW(file.root_path().c_str()) != DRIVE_FIXED)
        return false;

    TrainingFileHandle lease{CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                         nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)};
    BY_HANDLE_FILE_INFORMATION id{};
    FILE_BASIC_INFO dates{};
    if (lease.value == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(lease.value, &id) ||
        !GetFileInformationByHandleEx(lease.value, FileBasicInfo, &dates, sizeof dates) ||
        !dates.ChangeTime.QuadPart || (!id.nFileIndexHigh && !id.nFileIndexLow))
        return false;

    const auto expected_size = PC_TRAINING_DISC_BYTES;
    uint64_t size = (uint64_t(id.nFileSizeHigh) << 32) | id.nFileSizeLow;
    if (!expected_size || size != expected_size) return false;
    std::ostringstream stamp;
    stamp << std::hex << id.dwVolumeSerialNumber << '-' << id.nFileIndexHigh << '-' << id.nFileIndexLow
          << '-' << dates.CreationTime.QuadPart << '-' << dates.ChangeTime.QuadPart
          << '-' << dates.LastWriteTime.QuadPart << '-' << size << '-';
    stamp << PC_TRAINING_DISC_SHA1;
    auto cache = std::filesystem::path(cache_root) / "MeleeTrainingLab" / "verified-discs";
    auto receipt = cache / (stamp.str() + ".ok");
    std::string proof;
    std::ifstream prior(receipt, std::ios::binary);
    std::getline(prior, proof);
    prior.close();
    if (proof != stamp.str()) {
        std::atomic_bool cancel{false};
        std::atomic_uint progress{0};
        result = verify_disc(path, cancel, progress);
        if (result.state != VerifyState::Verified) return true;
        std::filesystem::create_directories(cache, ec);
        if (!ec) {
            auto tmp = receipt;
            tmp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            out << stamp.str() << '\n';
            out.close();
            if (out) MoveFileExW(tmp.c_str(), receipt.c_str(), MOVEFILE_REPLACE_EXISTING);
            std::filesystem::remove(tmp, ec);
        }
        std::fputs("Training disc: verified asset image\n", stderr);
    } else {
        result = {VerifyState::Verified, "Verified asset image."};
        std::fputs("Training disc: reused verified asset image\n", stderr);
    }
    if (training_disc_lease.value != INVALID_HANDLE_VALUE) CloseHandle(training_disc_lease.value);
    training_disc_lease.value = lease.value;
    lease.value = INVALID_HANDLE_VALUE;
    return true;
}
}
}
#endif
