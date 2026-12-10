#pragma once

#include <Windows.h>
#include <cstdint>
#include <filesystem>

namespace yanEngine {

namespace storage {
class VerificationLease {
public:
    explicit VerificationLease(const std::filesystem::path& root, bool cleanup = false) {
        const auto directory = root / L"generated";
        std::error_code error;
        if (!cleanup) std::filesystem::create_directory(directory, error);
        const auto attributes = GetFileAttributesW(directory.c_str());
        if (error || attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
            (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return;
        const auto path = directory / L".storage-verification.lock";
        const DWORD access = cleanup ? GENERIC_READ | GENERIC_WRITE : GENERIC_READ;
        const DWORD share = cleanup ? 0 : FILE_SHARE_READ;

        for (int32_t attempt = 0; attempt < (cleanup ? 1 : 40); ++attempt) {
            const auto handle = CreateFileW(path.c_str(), access, share, nullptr, OPEN_ALWAYS,
                FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
            if (handle != INVALID_HANDLE_VALUE) {
                BY_HANDLE_FILE_INFORMATION info{};
                if (GetFileInformationByHandle(handle, &info) && info.nNumberOfLinks == 1 &&
                    !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) {
                    handle_ = handle;
                } else {
                    CloseHandle(handle);
                }
                return;
            }
            if (cleanup || GetLastError() != ERROR_SHARING_VIOLATION) return;
            Sleep(25);
        }
    }

    ~VerificationLease() { if (handle_) CloseHandle(handle_); }
    VerificationLease(const VerificationLease&) = delete;
    VerificationLease& operator=(const VerificationLease&) = delete;
    explicit operator bool() const { return handle_ != nullptr; }

private:
    HANDLE handle_ = nullptr;
};
}

} // namespace yanEngine
