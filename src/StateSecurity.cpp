#include "StateSecurity.h"

#include "AppState.h"

#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

namespace wss {
namespace {

constexpr wchar_t kTrustedDirSddl[] =
    L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)";

struct LocalAllocPtr {
    explicit LocalAllocPtr(void* value = nullptr) : ptr(value) {}
    ~LocalAllocPtr() {
        if (ptr != nullptr) {
            LocalFree(ptr);
        }
    }
    void* ptr = nullptr;
};

bool IsBroadWriteMask(ACCESS_MASK mask) {
    constexpr ACCESS_MASK writeMask =
        GENERIC_ALL |
        GENERIC_WRITE |
        FILE_GENERIC_WRITE |
        FILE_ADD_FILE |
        FILE_ADD_SUBDIRECTORY |
        FILE_WRITE_ATTRIBUTES |
        FILE_WRITE_EA |
        DELETE |
        WRITE_DAC |
        WRITE_OWNER;
    return (mask & writeMask) != 0;
}

bool SidMatches(PSID sid, const wchar_t* sidText) {
    PSID expected = nullptr;
    if (ConvertStringSidToSidW(sidText, &expected) != TRUE) {
        return false;
    }
    LocalAllocPtr expectedOwner(expected);
    return EqualSid(sid, expected) == TRUE;
}

bool IsBroadUserSid(PSID sid) {
    return SidMatches(sid, L"S-1-1-0") ||
           SidMatches(sid, L"S-1-5-11") ||
           SidMatches(sid, L"S-1-5-32-545");
}

bool DirectoryHasBroadWriteAce(const std::wstring& dir, std::wstring& report) {
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    PACL dacl = nullptr;
    const DWORD err = GetNamedSecurityInfoW(
        const_cast<LPWSTR>(dir.c_str()),
        SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION,
        nullptr,
        nullptr,
        &dacl,
        nullptr,
        &descriptor);

    LocalAllocPtr descriptorOwner(descriptor);
    if (err != ERROR_SUCCESS) {
        report += L"GetNamedSecurityInfo failed: " + WinError(err) + L"\n";
        return true;
    }
    if (dacl == nullptr) {
        report += L"Directory has a null DACL.\n";
        return true;
    }

    for (DWORD i = 0; i < dacl->AceCount; ++i) {
        void* ace = nullptr;
        if (GetAce(dacl, i, &ace) != TRUE || ace == nullptr) {
            continue;
        }

        auto* header = static_cast<ACE_HEADER*>(ace);
        if (header->AceType != ACCESS_ALLOWED_ACE_TYPE) {
            continue;
        }

        auto* allowed = static_cast<ACCESS_ALLOWED_ACE*>(ace);
        if (IsBroadWriteMask(allowed->Mask) && IsBroadUserSid(&allowed->SidStart)) {
            report += L"Directory grants broad write access to Users/Everyone.\n";
            return true;
        }
    }

    return false;
}

bool DirectoryOwnerTrusted(const std::wstring& dir, std::wstring& report) {
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    PSID owner = nullptr;
    const DWORD err = GetNamedSecurityInfoW(
        const_cast<LPWSTR>(dir.c_str()),
        SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION,
        &owner,
        nullptr,
        nullptr,
        nullptr,
        &descriptor);

    LocalAllocPtr descriptorOwner(descriptor);
    if (err != ERROR_SUCCESS) {
        report += L"GetNamedSecurityInfo(owner) failed: " + WinError(err) + L"\n";
        return false;
    }
    if (owner == nullptr) {
        report += L"Directory owner is missing.\n";
        return false;
    }
    if (SidMatches(owner, L"S-1-5-18") || SidMatches(owner, L"S-1-5-32-544")) {
        return true;
    }
    report += L"Directory owner is not LocalSystem or Administrators.\n";
    return false;
}

bool ApplyTrustedDacl(const std::wstring& dir, std::wstring& report) {
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (ConvertStringSecurityDescriptorToSecurityDescriptorW(
            kTrustedDirSddl,
            SDDL_REVISION_1,
            &descriptor,
            nullptr) != TRUE) {
        report += L"ConvertStringSecurityDescriptorToSecurityDescriptor failed: ";
        report += WinError(GetLastError()) + L"\n";
        return false;
    }

    LocalAllocPtr descriptorOwner(descriptor);
    PACL dacl = nullptr;
    BOOL daclPresent = FALSE;
    BOOL daclDefaulted = FALSE;
    if (GetSecurityDescriptorDacl(descriptor, &daclPresent, &dacl, &daclDefaulted) != TRUE ||
        daclPresent != TRUE ||
        dacl == nullptr) {
        report += L"Trusted DACL descriptor is invalid.\n";
        return false;
    }

    const DWORD err = SetNamedSecurityInfoW(
        const_cast<LPWSTR>(dir.c_str()),
        SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
        nullptr,
        nullptr,
        dacl,
        nullptr);

    if (err != ERROR_SUCCESS) {
        report += L"SetNamedSecurityInfo failed: " + WinError(err) + L"\n";
        return false;
    }
    return true;
}

bool CreateTrustedDirectory(const std::wstring& dir, std::wstring& report) {
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (ConvertStringSecurityDescriptorToSecurityDescriptorW(
            kTrustedDirSddl,
            SDDL_REVISION_1,
            &descriptor,
            nullptr) != TRUE) {
        report += L"ConvertStringSecurityDescriptorToSecurityDescriptor failed: ";
        report += WinError(GetLastError()) + L"\n";
        return false;
    }

    LocalAllocPtr descriptorOwner(descriptor);
    SECURITY_ATTRIBUTES attrs{};
    attrs.nLength = sizeof(attrs);
    attrs.lpSecurityDescriptor = descriptor;

    if (CreateDirectoryW(dir.c_str(), &attrs) == TRUE) {
        return true;
    }

    const DWORD err = GetLastError();
    if (err == ERROR_ALREADY_EXISTS) {
        return true;
    }
    report += L"CreateDirectory failed: " + WinError(err) + L"\n";
    return false;
}

}

bool EnsureTrustedDefaultStateDir(const std::wstring& dir, std::wstring& report) {
    DWORD attr = GetFileAttributesW(dir.c_str());

    if (attr == INVALID_FILE_ATTRIBUTES && !CreateTrustedDirectory(dir, report)) {
        return false;
    }

    attr = GetFileAttributesW(dir.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) {
        report += L"State directory does not exist after create.\n";
        return false;
    }
    if ((attr & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        report += L"State path exists but is not a directory.\n";
        return false;
    }
    if ((attr & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        report += L"State directory is a reparse point.\n";
        return false;
    }
    if (!DirectoryOwnerTrusted(dir, report)) {
        return false;
    }
    if (DirectoryHasBroadWriteAce(dir, report)) {
        return false;
    }
    return ApplyTrustedDacl(dir, report);
}

}
