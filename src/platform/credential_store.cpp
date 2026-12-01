module;

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#endif

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

module wt.platform.credential_store;

namespace wealthtracker::platform {
namespace {

bool valid_utf8(std::string_view value) {
    for (std::size_t index = 0; index < value.size();) {
        const auto first = static_cast<std::uint8_t>(value[index]);
        if (first <= 0x7fU) {
            ++index;
            continue;
        }
        if (first >= 0xc2U && first <= 0xdfU) {
            if (index + 1 >= value.size()) {
                return false;
            }
            const auto second = static_cast<std::uint8_t>(value[index + 1]);
            if (second < 0x80U || second > 0xbfU) {
                return false;
            }
            index += 2;
            continue;
        }
        if (first >= 0xe0U && first <= 0xefU) {
            if (index + 2 >= value.size()) {
                return false;
            }
            const auto second = static_cast<std::uint8_t>(value[index + 1]);
            const auto third = static_cast<std::uint8_t>(value[index + 2]);
            const bool valid_second =
                second >= 0x80U && second <= 0xbfU &&
                (first != 0xe0U || second >= 0xa0U) &&
                (first != 0xedU || second <= 0x9fU);
            if (!valid_second || third < 0x80U || third > 0xbfU) {
                return false;
            }
            index += 3;
            continue;
        }
        if (first >= 0xf0U && first <= 0xf4U) {
            if (index + 3 >= value.size()) {
                return false;
            }
            const auto second = static_cast<std::uint8_t>(value[index + 1]);
            const auto third = static_cast<std::uint8_t>(value[index + 2]);
            const auto fourth = static_cast<std::uint8_t>(value[index + 3]);
            const bool valid_second =
                second >= 0x80U && second <= 0xbfU &&
                (first != 0xf0U || second >= 0x90U) &&
                (first != 0xf4U || second <= 0x8fU);
            if (!valid_second || third < 0x80U || third > 0xbfU ||
                fourth < 0x80U || fourth > 0xbfU) {
                return false;
            }
            index += 4;
            continue;
        }
        return false;
    }
    return true;
}

bool valid_identifier(std::string_view value) {
    return !value.empty() && value.size() <= 1'024 &&
           value.find('\0') == std::string_view::npos && valid_utf8(value);
}

class UnsupportedCredentialStore final : public CredentialStore {
public:
    explicit UnsupportedCredentialStore(std::string service)
        : service_(std::move(service)) {}

    std::expected<void, CredentialError> put(
        std::string_view,
        std::span<const std::byte>) override {
        return std::unexpected(error());
    }

    std::expected<SecureBuffer, CredentialError> get(std::string_view) override {
        return std::unexpected(error());
    }

    std::expected<void, CredentialError> remove(std::string_view) override {
        return std::unexpected(error());
    }

    bool supported() const noexcept override {
        return false;
    }

private:
    CredentialError error() const {
        return CredentialError{
            CredentialErrorCode::unsupported,
            0,
            "no secure system credential store is available for service " + service_};
    }

    std::string service_;
};

#if defined(__APPLE__)

CredentialError invalid_account() {
    return CredentialError{
        CredentialErrorCode::invalid_argument, 0, "credential account must not be empty"};
}

constexpr std::size_t maximum_secret_size = 65'536;

template <typename T>
class CfRef final {
public:
    explicit CfRef(T value = nullptr) noexcept : value_(value) {}
    ~CfRef() {
        if (value_ != nullptr) {
            CFRelease(value_);
        }
    }
    CfRef(const CfRef&) = delete;
    CfRef& operator=(const CfRef&) = delete;
    T get() const noexcept { return value_; }

private:
    T value_;
};

CfRef<CFStringRef> make_cf_string(std::string_view value) {
    return CfRef<CFStringRef>(CFStringCreateWithBytes(
        kCFAllocatorDefault,
        reinterpret_cast<const UInt8*>(value.data()),
        static_cast<CFIndex>(value.size()),
        kCFStringEncodingUTF8,
        false));
}

CredentialError keychain_error(OSStatus status, std::string operation) {
    CredentialErrorCode code = CredentialErrorCode::platform_error;
    if (status == errSecItemNotFound) {
        code = CredentialErrorCode::not_found;
    } else if (status == errSecAuthFailed || status == errSecInteractionNotAllowed ||
               status == errSecUserCanceled) {
        code = CredentialErrorCode::access_denied;
    }
    return CredentialError{code, static_cast<long>(status), std::move(operation)};
}

class MacCredentialStore final : public CredentialStore {
public:
    explicit MacCredentialStore(std::string service) : service_(std::move(service)) {}

    std::expected<void, CredentialError> put(
        std::string_view account,
        std::span<const std::byte> secret) override {
        if (!valid_identifier(account) || secret.empty() || secret.size() > maximum_secret_size) {
            return std::unexpected(!valid_identifier(account)
                                       ? invalid_account()
                                       : CredentialError{CredentialErrorCode::invalid_argument,
                                                         0,
                                                         "credential secret size is invalid"});
        }
        auto service = make_cf_string(service_);
        auto account_name = make_cf_string(account);
        if (service.get() == nullptr || account_name.get() == nullptr) {
            return std::unexpected(CredentialError{
                CredentialErrorCode::platform_error, 0, "encode Keychain attributes"});
        }

        const void* query_keys[] = {kSecClass, kSecAttrService, kSecAttrAccount};
        const void* query_values[] = {
            kSecClassGenericPassword, service.get(), account_name.get()};
        CfRef<CFDictionaryRef> query(CFDictionaryCreate(
            kCFAllocatorDefault,
            query_keys,
            query_values,
            3,
            &kCFTypeDictionaryKeyCallBacks,
            &kCFTypeDictionaryValueCallBacks));
        if (query.get() == nullptr) {
            return std::unexpected(CredentialError{
                CredentialErrorCode::platform_error, 0, "create Keychain query"});
        }
        // Reference the caller's secure buffer only for the duration of this
        // synchronous call instead of creating an additional unwipeable CFData copy.
        CfRef<CFDataRef> secret_data(CFDataCreateWithBytesNoCopy(
            kCFAllocatorDefault,
            reinterpret_cast<const UInt8*>(secret.data()),
            static_cast<CFIndex>(secret.size()),
            kCFAllocatorNull));
        if (secret_data.get() == nullptr) {
            return std::unexpected(CredentialError{
                CredentialErrorCode::platform_error, 0, "create Keychain secret view"});
        }
        const void* update_keys[] = {kSecValueData, kSecAttrAccessible};
        const void* update_values[] = {
            secret_data.get(), kSecAttrAccessibleWhenUnlockedThisDeviceOnly};
        CfRef<CFDictionaryRef> update(CFDictionaryCreate(
            kCFAllocatorDefault,
            update_keys,
            update_values,
            2,
            &kCFTypeDictionaryKeyCallBacks,
            &kCFTypeDictionaryValueCallBacks));
        if (update.get() == nullptr) {
            return std::unexpected(CredentialError{
                CredentialErrorCode::platform_error, 0, "create Keychain update"});
        }
        const OSStatus update_status = SecItemUpdate(query.get(), update.get());
        if (update_status == errSecSuccess) {
            return {};
        }
        if (update_status != errSecItemNotFound) {
            return std::unexpected(keychain_error(update_status, "update Keychain item"));
        }

        const void* add_keys[] = {
            kSecClass, kSecAttrService, kSecAttrAccount, kSecValueData, kSecAttrAccessible};
        const void* add_values[] = {
            kSecClassGenericPassword,
            service.get(),
            account_name.get(),
            secret_data.get(),
            kSecAttrAccessibleWhenUnlockedThisDeviceOnly};
        CfRef<CFDictionaryRef> add(CFDictionaryCreate(
            kCFAllocatorDefault,
            add_keys,
            add_values,
            5,
            &kCFTypeDictionaryKeyCallBacks,
            &kCFTypeDictionaryValueCallBacks));
        if (add.get() == nullptr) {
            return std::unexpected(CredentialError{
                CredentialErrorCode::platform_error, 0, "create Keychain item"});
        }
        const OSStatus status = SecItemAdd(add.get(), nullptr);
        if (status != errSecSuccess) {
            return std::unexpected(keychain_error(status, "store Keychain item"));
        }
        return {};
    }

    std::expected<SecureBuffer, CredentialError> get(std::string_view account) override {
        if (!valid_identifier(account)) {
            return std::unexpected(invalid_account());
        }
        auto service = make_cf_string(service_);
        auto account_name = make_cf_string(account);
        if (service.get() == nullptr || account_name.get() == nullptr) {
            return std::unexpected(CredentialError{
                CredentialErrorCode::platform_error, 0, "encode Keychain attributes"});
        }
        const void* keys[] = {
            kSecClass, kSecAttrService, kSecAttrAccount, kSecReturnData, kSecMatchLimit};
        const void* values[] = {
            kSecClassGenericPassword,
            service.get(),
            account_name.get(),
            kCFBooleanTrue,
            kSecMatchLimitOne};
        CfRef<CFDictionaryRef> query(CFDictionaryCreate(
            kCFAllocatorDefault,
            keys,
            values,
            5,
            &kCFTypeDictionaryKeyCallBacks,
            &kCFTypeDictionaryValueCallBacks));
        if (query.get() == nullptr) {
            return std::unexpected(CredentialError{
                CredentialErrorCode::platform_error, 0, "create Keychain query"});
        }
        CFTypeRef raw_result = nullptr;
        const OSStatus status = SecItemCopyMatching(query.get(), &raw_result);
        if (status != errSecSuccess) {
            if (raw_result != nullptr) {
                CFRelease(raw_result);
            }
            return std::unexpected(keychain_error(status, "read Keychain item"));
        }
        if (raw_result == nullptr || CFGetTypeID(raw_result) != CFDataGetTypeID()) {
            if (raw_result != nullptr) {
                CFRelease(raw_result);
            }
            return std::unexpected(CredentialError{
                CredentialErrorCode::platform_error, 0, "Keychain returned invalid data"});
        }
        CfRef<CFDataRef> data(static_cast<CFDataRef>(raw_result));
        const auto size = static_cast<std::size_t>(CFDataGetLength(data.get()));
        if (size == 0 || size > maximum_secret_size || CFDataGetBytePtr(data.get()) == nullptr) {
            return std::unexpected(CredentialError{
                CredentialErrorCode::platform_error, 0, "Keychain item size is invalid"});
        }
        auto secret = SecureBuffer::create(size);
        if (!secret) {
            return std::unexpected(CredentialError{
                CredentialErrorCode::platform_error, 0, secret.error().message});
        }
        std::memcpy(secret->data(), CFDataGetBytePtr(data.get()), size);
        return std::move(*secret);
    }

    std::expected<void, CredentialError> remove(std::string_view account) override {
        if (!valid_identifier(account)) {
            return std::unexpected(invalid_account());
        }
        auto service = make_cf_string(service_);
        auto account_name = make_cf_string(account);
        if (service.get() == nullptr || account_name.get() == nullptr) {
            return std::unexpected(CredentialError{
                CredentialErrorCode::platform_error, 0, "encode Keychain attributes"});
        }
        const void* keys[] = {kSecClass, kSecAttrService, kSecAttrAccount};
        const void* values[] = {
            kSecClassGenericPassword, service.get(), account_name.get()};
        CfRef<CFDictionaryRef> query(CFDictionaryCreate(
            kCFAllocatorDefault,
            keys,
            values,
            3,
            &kCFTypeDictionaryKeyCallBacks,
            &kCFTypeDictionaryValueCallBacks));
        if (query.get() == nullptr) {
            return std::unexpected(CredentialError{
                CredentialErrorCode::platform_error, 0, "create Keychain query"});
        }
        const OSStatus status = SecItemDelete(query.get());
        if (status == errSecItemNotFound) {
            return {};
        }
        if (status != errSecSuccess) {
            return std::unexpected(keychain_error(status, "remove Keychain item"));
        }
        return {};
    }

    bool supported() const noexcept override {
        return true;
    }

private:
    std::string service_;
};

#endif

}  // namespace

#if defined(__ANDROID__)
std::unique_ptr<CredentialStore> make_android_credential_store(std::string service);
#endif

std::unique_ptr<CredentialStore> make_system_credential_store(std::string service_name) {
    if (!valid_identifier(service_name)) {
        return std::make_unique<UnsupportedCredentialStore>(std::move(service_name));
    }
#if defined(__APPLE__)
    return make_bundled_credential_store(
        std::make_unique<MacCredentialStore>(std::move(service_name)));
#elif defined(__ANDROID__)
    return make_bundled_credential_store(
        make_android_credential_store(std::move(service_name)));
#else
    return std::make_unique<UnsupportedCredentialStore>(std::move(service_name));
#endif
}

}  // namespace wealthtracker::platform
