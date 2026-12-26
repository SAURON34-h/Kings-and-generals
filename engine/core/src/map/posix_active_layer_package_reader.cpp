#include "strategos/map/posix_active_layer_package_reader.hpp"

#include "strategos/map/map_layer_catalog_reader.hpp"

#include <array>
#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <new>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <memory>
#include <sys/file.h>
#include <fstream>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace strategos::map {

class PosixGenerationLease final {
public:
    explicit PosixGenerationLease(int fd) noexcept : fd_(fd) {}
    ~PosixGenerationLease() { if (fd_ >= 0) (void)::close(fd_); }
    PosixGenerationLease(const PosixGenerationLease&) = delete;
    PosixGenerationLease& operator=(const PosixGenerationLease&) = delete;
private:
    int fd_ = -1;
};

namespace {
class ScopedFd final {
public:
    explicit ScopedFd(int fd = -1) noexcept : fd_(fd) {}
    ~ScopedFd() { if (fd_ >= 0) (void)::close(fd_); }
    ScopedFd(const ScopedFd&) = delete;
    ScopedFd& operator=(const ScopedFd&) = delete;
    [[nodiscard]] int get() const noexcept { return fd_; }
    [[nodiscard]] int release() noexcept { const int value = fd_; fd_ = -1; return value; }
private:
    int fd_;
};

class PosixFileLayerStream final : public LayerPayloadStream {
public:
    explicit PosixFileLayerStream(int fd) noexcept : fd_(fd) {}
    ~PosixFileLayerStream() override { if (fd_ >= 0) (void)::close(fd_); }

    LayerPayloadReadStatus Read(std::span<std::byte> destination, std::size_t& bytes_read) noexcept override {
        bytes_read = 0;
        if (fd_ < 0 || destination.empty()) return LayerPayloadReadStatus::kError;
        for (;;) {
            const auto count = ::read(fd_, destination.data(), destination.size());
            if (count > 0) {
                bytes_read = static_cast<std::size_t>(count);
                return LayerPayloadReadStatus::kData;
            }
            if (count == 0) return LayerPayloadReadStatus::kEnd;
            if (errno != EINTR) return LayerPayloadReadStatus::kError;
        }
    }
private:
    int fd_ = -1;
};

bool ReadExact(int fd, std::span<std::byte> output) noexcept {
    std::size_t offset = 0;
    while (offset < output.size()) {
        const auto count = ::read(fd, output.data() + offset, output.size() - offset);
        if (count > 0) {
            offset += static_cast<std::size_t>(count);
            continue;
        }
        if (count < 0 && errno == EINTR) continue;
        return false;
    }
    return true;
}

bool ValidGenerationPointer(std::string_view content, std::string& generation) {
    if (content.size() < 3U || content.size() > 97U || content.back() != '\n' ||
        content.find('\n') != content.size() - 1U) return false;
    const auto value = content.substr(0, content.size() - 1U);
    if (value.empty() || value.size() > 96U || value.front() == '-' || value.back() == '-') return false;
    bool previous_hyphen = false;
    for (const char c : value) {
        if (c == '-') {
            if (previous_hyphen) return false;
            previous_hyphen = true;
        } else if (c >= '0' && c <= '9') {
            previous_hyphen = false;
        } else {
            return false;
        }
    }
    generation.assign(value);
    return true;
}

PosixActivePackageResult Invalid(PosixActivePackageCode code, std::string generation = {}) {
    PosixActivePackageResult result;
    result.code = code;
    result.generation_id = std::move(generation);
    return result;
}
}  // namespace

PosixLayerPayloadSource::PosixLayerPayloadSource(const std::filesystem::path& package_directory) noexcept
    : package_directory_fd_(::open(package_directory.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW)) {}

PosixLayerPayloadSource::PosixLayerPayloadSource(const int owned_package_directory_fd) noexcept
    : package_directory_fd_(owned_package_directory_fd) {}

PosixLayerPayloadSource::~PosixLayerPayloadSource() {
    if (package_directory_fd_ >= 0) (void)::close(package_directory_fd_);
}

LayerPayloadStream* PosixLayerPayloadSource::Open(std::string_view safe_relative_path) noexcept {
    if (package_directory_fd_ < 0 || !IsSafeLayerRelativePath(safe_relative_path)) return nullptr;
    int current_fd = ::dup(package_directory_fd_);
    if (current_fd < 0) return nullptr;

    std::size_t start = 0;
    while (true) {
        const auto separator = safe_relative_path.find('/', start);
        const auto end = separator == std::string_view::npos ? safe_relative_path.size() : separator;
        const auto component_length = end - start;
        std::array<char, 256> component{};
        if (component_length == 0U || component_length >= component.size()) {
            (void)::close(current_fd);
            return nullptr;
        }
        std::copy_n(safe_relative_path.data() + start, component_length, component.data());
        const bool final_component = separator == std::string_view::npos;
        const int flags = O_RDONLY | O_CLOEXEC | O_NOFOLLOW | (final_component ? 0 : O_DIRECTORY);
        const int next_fd = ::openat(current_fd, component.data(), flags);
        (void)::close(current_fd);
        if (next_fd < 0) return nullptr;
        if (final_component) {
            auto* stream = new (std::nothrow) PosixFileLayerStream(next_fd);
            if (stream == nullptr) (void)::close(next_fd);
            return stream;
        }
        current_fd = next_fd;
        start = separator + 1U;
    }
}

void PosixLayerPayloadSource::Close(LayerPayloadStream& stream) noexcept {
    delete &stream;
}

PosixActivePackageResult ReadActiveLayerPackage(
    const std::filesystem::path& package_root,
    std::span<const MapLayerDataFormatSupport> supported_formats,
    std::span<const LayerPayloadLimit> limits,
    StgLayerCatalog& destination) {
    ScopedFd root_fd(::open(package_root.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
    if (root_fd.get() < 0) return Invalid(PosixActivePackageCode::kPackageUnavailable);

    // Legacy package roots may be read-only and predate the global lock file.
    // Such generations are safe to read without a lease only when their own
    // lease marker is also absent; the collector conservatively never deletes them.
    ScopedFd gc_lock_fd(::openat(root_fd.get(), ".generation-gc.lock", O_RDONLY | O_CLOEXEC | O_NOFOLLOW));
    const bool gc_coordination_available = gc_lock_fd.get() >= 0;
    if (!gc_coordination_available && errno != ENOENT)
        return Invalid(PosixActivePackageCode::kPackageUnavailable);
    if (gc_coordination_available && ::flock(gc_lock_fd.get(), LOCK_SH) != 0)
        return Invalid(PosixActivePackageCode::kPackageUnavailable);

    ScopedFd pointer_fd(::openat(root_fd.get(), "active.stglayer", O_RDONLY | O_CLOEXEC | O_NOFOLLOW));
    if (pointer_fd.get() < 0) return Invalid(PosixActivePackageCode::kInvalidPointer);
    struct stat pointer_stat {};
    if (::fstat(pointer_fd.get(), &pointer_stat) != 0 || !S_ISREG(pointer_stat.st_mode) ||
        pointer_stat.st_size < 3 || pointer_stat.st_size > 97) {
        return Invalid(PosixActivePackageCode::kInvalidPointer);
    }
    std::string pointer_content(static_cast<std::size_t>(pointer_stat.st_size), '\0');
    if (!ReadExact(pointer_fd.get(), std::as_writable_bytes(std::span<char>(pointer_content.data(), pointer_content.size())))) {
        return Invalid(PosixActivePackageCode::kInvalidPointer);
    }
    std::string generation;
    if (!ValidGenerationPointer(pointer_content, generation)) return Invalid(PosixActivePackageCode::kInvalidPointer);

    ScopedFd packages_fd(::openat(root_fd.get(), "packages", O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
    if (packages_fd.get() < 0) return Invalid(PosixActivePackageCode::kPackageUnavailable, generation);
    ScopedFd package_fd(::openat(packages_fd.get(), generation.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
    if (package_fd.get() < 0) return Invalid(PosixActivePackageCode::kPackageUnavailable, generation);

    ScopedFd lease_fd(::openat(package_fd.get(), ".reader-lease.lock", O_RDONLY | O_CLOEXEC | O_NOFOLLOW));
    const bool generation_has_lease_marker = lease_fd.get() >= 0;
    if (!generation_has_lease_marker && errno != ENOENT)
        return Invalid(PosixActivePackageCode::kPackageUnavailable, generation);
    // A lease marker without the global coordination file indicates a damaged
    // or concurrently initialized root. Fail closed rather than race collection.
    if (generation_has_lease_marker && !gc_coordination_available)
        return Invalid(PosixActivePackageCode::kPackageUnavailable, generation);
    if (generation_has_lease_marker && ::flock(lease_fd.get(), LOCK_SH) != 0)
        return Invalid(PosixActivePackageCode::kPackageUnavailable, generation);

    ScopedFd catalog_fd(::openat(package_fd.get(), "layers.stglayer", O_RDONLY | O_CLOEXEC | O_NOFOLLOW));
    if (catalog_fd.get() < 0) return Invalid(PosixActivePackageCode::kCatalogUnavailable, generation);
    struct stat catalog_stat {};
    if (::fstat(catalog_fd.get(), &catalog_stat) != 0 || !S_ISREG(catalog_stat.st_mode) ||
        catalog_stat.st_size < static_cast<off_t>(kStgLayerCatalogHeaderBytes) ||
        catalog_stat.st_size > static_cast<off_t>(kStgLayerCatalogMaximumBytes)) {
        return Invalid(PosixActivePackageCode::kCatalogUnavailable, generation);
    }
    std::vector<std::byte> catalog_bytes(static_cast<std::size_t>(catalog_stat.st_size));
    if (!ReadExact(catalog_fd.get(), std::span<std::byte>(catalog_bytes.data(), catalog_bytes.size()))) return Invalid(PosixActivePackageCode::kCatalogUnavailable, generation);

    StgLayerCatalog parsed;
    if (!StgLayerCatalogReader::Read(catalog_bytes, supported_formats, parsed).ok()) {
        return Invalid(PosixActivePackageCode::kCatalogRejected, generation);
    }

    PosixLayerPayloadSource payload_source(package_fd.release());
    const auto preflight = PreflightLayerPackage(parsed, limits, payload_source);
    PosixActivePackageResult result;
    result.generation_id = generation;
    result.preflight = preflight;
    if (!preflight.ready()) {
        result.code = PosixActivePackageCode::kPayloadPreflightFailed;
        return result;
    }
    destination = std::move(parsed);
    if (generation_has_lease_marker)
        result.reader_lease = std::make_shared<PosixGenerationLease>(lease_fd.release());
    result.code = PosixActivePackageCode::kReady;
    return result;
}


bool CollectUnusedLayerPackageGenerations(
    const std::filesystem::path& package_root, std::size_t& removed_generations) {
    removed_generations = 0;
    ScopedFd root_fd(::open(package_root.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
    if (root_fd.get() < 0) return false;
    ScopedFd gc_lock_fd(::openat(root_fd.get(), ".generation-gc.lock",
                                 O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600));
    if (gc_lock_fd.get() < 0 || ::flock(gc_lock_fd.get(), LOCK_EX) != 0) return false;

    ScopedFd pointer_fd(::openat(root_fd.get(), "active.stglayer", O_RDONLY | O_CLOEXEC | O_NOFOLLOW));
    if (pointer_fd.get() < 0) return false;
    struct stat pointer_stat {};
    if (::fstat(pointer_fd.get(), &pointer_stat) != 0 || !S_ISREG(pointer_stat.st_mode) ||
        pointer_stat.st_size < 3 || pointer_stat.st_size > 97) return false;
    std::string pointer_content(static_cast<std::size_t>(pointer_stat.st_size), '\0');
    if (!ReadExact(pointer_fd.get(), std::as_writable_bytes(
            std::span<char>(pointer_content.data(), pointer_content.size())))) return false;
    std::string active_generation;
    if (!ValidGenerationPointer(pointer_content, active_generation)) return false;

    const auto packages_path = package_root / "packages";
    ScopedFd packages_fd(::openat(root_fd.get(), "packages", O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
    if (packages_fd.get() < 0) return false;
    std::error_code error;
    for (std::filesystem::directory_iterator it(packages_path, error), end; !error && it != end; it.increment(error)) {
        const auto name = it->path().filename().string();
        if (name == active_generation) continue;
        const auto status = it->symlink_status(error);
        if (error) return false;
        if (!std::filesystem::is_directory(status) || std::filesystem::is_symlink(status)) continue;
        ScopedFd generation_fd(::openat(packages_fd.get(), name.c_str(),
                                        O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
        if (generation_fd.get() < 0) return false;
        ScopedFd lease_fd(::openat(generation_fd.get(), ".reader-lease.lock",
                                   O_RDWR | O_CLOEXEC | O_NOFOLLOW));
        // Legacy generations without a lease marker cannot be proven unused.
        if (lease_fd.get() < 0) continue;
        if (::flock(lease_fd.get(), LOCK_EX | LOCK_NB) != 0) {
            if (errno == EWOULDBLOCK || errno == EAGAIN) continue;
            return false;
        }
        std::filesystem::remove_all(it->path(), error);
        if (error) return false;
        ++removed_generations;
    }
    return !error;
}

}  // namespace strategos::map
