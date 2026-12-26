#include "strategos/map/posix_atomic_layer_package_sink.hpp"

#include "strategos/map/map_layer_catalog_reader.hpp"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <fcntl.h>
#include <unistd.h>
#include <sys/file.h>

namespace strategos::map {
namespace {
std::atomic<std::uint64_t> g_generation_counter{0};

std::string MakeGenerationId() {
    const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto counter = g_generation_counter.fetch_add(1, std::memory_order_relaxed);
    return std::to_string(static_cast<std::uint64_t>(::getpid())) + "-" +
           std::to_string(static_cast<std::uint64_t>(ticks)) + "-" + std::to_string(counter);
}

bool SyncFile(const std::filesystem::path& path) noexcept {
    const int fd = ::open(path.c_str(), O_WRONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return false;
    const bool ok = ::fsync(fd) == 0;
    (void)::close(fd);
    return ok;
}

bool SyncDirectory(const std::filesystem::path& path) noexcept {
    const int fd = ::open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) return false;
    const bool ok = ::fsync(fd) == 0;
    (void)::close(fd);
    return ok;
}

bool WritePointerFile(const std::filesystem::path& path, std::string_view generation) noexcept {
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) return false;
    auto write_all = [fd](const char* data, std::size_t size) noexcept {
        std::size_t offset = 0;
        while (offset < size) {
            const auto count = ::write(fd, data + offset, size - offset);
            if (count > 0) {
                offset += static_cast<std::size_t>(count);
                continue;
            }
            if (count < 0 && errno == EINTR) continue;
            return false;
        }
        return true;
    };
    constexpr char newline = '\n';
    bool ok = write_all(generation.data(), generation.size()) && write_all(&newline, 1U);
    if (ok) ok = ::fsync(fd) == 0;
    (void)::close(fd);
    if (!ok) (void)::unlink(path.c_str());
    return ok;
}

bool CleanupAbandonedStaging(const std::filesystem::path& root) noexcept {
    std::error_code error;
    for (std::filesystem::directory_iterator it(root, error), end; !error && it != end; it.increment(error)) {
        const auto name = it->path().filename().string();
        const bool abandoned_stage = name.rfind(".staging-", 0U) == 0U;
        const bool abandoned_pointer = name.rfind(".active-", 0U) == 0U &&
                                       name.size() >= 5U && name.substr(name.size() - 4U) == ".tmp";
        if (!abandoned_stage && !abandoned_pointer) continue;
        std::filesystem::remove_all(it->path(), error);
        if (error) return false;
    }
    return !error;
}

void ReleaseWriterLock(int& lock_fd, int& gc_lock_fd) noexcept {
    if (lock_fd >= 0) {
        (void)::flock(lock_fd, LOCK_UN);
        (void)::close(lock_fd);
        lock_fd = -1;
    }
    if (gc_lock_fd >= 0) {
        (void)::flock(gc_lock_fd, LOCK_UN);
        (void)::close(gc_lock_fd);
        gc_lock_fd = -1;
    }
}
}  // namespace

PosixAtomicLayerPackageSink::PosixAtomicLayerPackageSink(std::filesystem::path package_root)
    : root_(std::move(package_root)), active_pointer_(root_ / "active.stglayer") {}

PosixAtomicLayerPackageSink::~PosixAtomicLayerPackageSink() { Abort(); }

bool PosixAtomicLayerPackageSink::Begin() noexcept {
    if (begun_ || lock_fd_ >= 0 || root_.empty()) return false;
    std::error_code error;
    std::filesystem::create_directories(root_ / "packages", error);
    if (error) return false;
    const auto packages_status = std::filesystem::symlink_status(root_ / "packages", error);
    if (error || !std::filesystem::is_directory(packages_status) ||
        std::filesystem::is_symlink(packages_status)) return false;

    generation_gc_lock_fd_ = ::open((root_ / ".generation-gc.lock").c_str(),
                                    O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (generation_gc_lock_fd_ < 0 || ::flock(generation_gc_lock_fd_, LOCK_SH) != 0) {
        if (generation_gc_lock_fd_ >= 0) (void)::close(generation_gc_lock_fd_);
        generation_gc_lock_fd_ = -1;
        return false;
    }
    lock_fd_ = ::open((root_ / ".publisher.lock").c_str(),
                      O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (lock_fd_ < 0) { ReleaseWriterLock(lock_fd_, generation_gc_lock_fd_); return false; }
    if (::flock(lock_fd_, LOCK_EX | LOCK_NB) != 0) {
        ReleaseWriterLock(lock_fd_, generation_gc_lock_fd_);
        return false;
    }
    if (!CleanupAbandonedStaging(root_)) {
        ReleaseWriterLock(lock_fd_, generation_gc_lock_fd_);
        return false;
    }

    for (unsigned attempt = 0; attempt < 16U; ++attempt) {
        generation_id_ = MakeGenerationId();
        staging_directory_ = root_ / (".staging-" + generation_id_);
        package_directory_ = root_ / "packages" / generation_id_;
        temporary_pointer_ = root_ / (".active-" + generation_id_ + ".tmp");
        if (std::filesystem::create_directory(staging_directory_, error)) {
            const int lease_fd = ::open((staging_directory_ / ".reader-lease.lock").c_str(),
                                        O_CREAT | O_EXCL | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
            if (lease_fd < 0 || ::fsync(lease_fd) != 0) {
                if (lease_fd >= 0) (void)::close(lease_fd);
                std::filesystem::remove_all(staging_directory_, error);
                ReleaseWriterLock(lock_fd_, generation_gc_lock_fd_);
                return false;
            }
            (void)::close(lease_fd);
            begun_ = true;
            package_directory_published_ = false;
            committed_ = false;
            return true;
        }
        if (error && error != std::errc::file_exists) {
            ReleaseWriterLock(lock_fd_, generation_gc_lock_fd_);
            return false;
        }
        error.clear();
    }
    ReleaseWriterLock(lock_fd_, generation_gc_lock_fd_);
    return false;
}

bool PosixAtomicLayerPackageSink::BeginFile(std::string_view safe_relative_path) noexcept {
    if (!begun_ || current_file_.is_open() || !IsSafeLayerRelativePath(safe_relative_path)) return false;
    const std::filesystem::path relative{std::string(safe_relative_path)};
    current_file_path_ = staging_directory_ / relative;
    std::error_code error;
    std::filesystem::create_directories(current_file_path_.parent_path(), error);
    if (error) {
        current_file_path_.clear();
        return false;
    }
    current_file_.open(current_file_path_, std::ios::binary | std::ios::out | std::ios::trunc);
    if (!current_file_) {
        current_file_path_.clear();
        return false;
    }
    return true;
}

bool PosixAtomicLayerPackageSink::WriteFileChunk(std::span<const std::byte> bytes) noexcept {
    if (!begun_ || !current_file_.is_open()) return false;
    if (bytes.empty()) return true;
    current_file_.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return current_file_.good();
}

bool PosixAtomicLayerPackageSink::EndFile() noexcept {
    if (!current_file_.is_open()) return false;
    current_file_.flush();
    const bool flushed = current_file_.good();
    current_file_.close();
    const bool closed = !current_file_.fail();
    const bool synced = flushed && closed && SyncFile(current_file_path_);
    current_file_path_.clear();
    return synced;
}

void PosixAtomicLayerPackageSink::CancelFile() noexcept {
    if (current_file_.is_open()) current_file_.close();
    if (!current_file_path_.empty()) {
        std::error_code error;
        std::filesystem::remove(current_file_path_, error);
    }
    current_file_path_.clear();
}

bool PosixAtomicLayerPackageSink::CommitAtomically() noexcept {
    if (!begun_ || current_file_.is_open()) return false;
    std::error_code error;
    std::filesystem::rename(staging_directory_, package_directory_, error);
    if (error) return false;
    package_directory_published_ = true;
    if (!SyncDirectory(package_directory_.parent_path())) return false;

    if (!WritePointerFile(temporary_pointer_, generation_id_)) return false;

    // POSIX rename replaces an existing regular file atomically when both paths
    // are on the same filesystem. Both paths live directly under package_root.
    std::filesystem::rename(temporary_pointer_, active_pointer_, error);
    if (error) return false;
    committed_ = true;
    begun_ = false;
    (void)SyncDirectory(root_);  // Best-effort directory durability after atomic visibility.
    ReleaseWriterLock(lock_fd_, generation_gc_lock_fd_);
    return true;
}

void PosixAtomicLayerPackageSink::Abort() noexcept {
    if (current_file_.is_open()) current_file_.close();
    std::error_code error;
    if (!current_file_path_.empty()) std::filesystem::remove(current_file_path_, error);
    if (!staging_directory_.empty()) std::filesystem::remove_all(staging_directory_, error);
    if (!temporary_pointer_.empty()) std::filesystem::remove(temporary_pointer_, error);
    if (package_directory_published_ && !committed_ && !package_directory_.empty()) {
        std::filesystem::remove_all(package_directory_, error);
    }
    current_file_path_.clear();
    begun_ = false;
    ReleaseWriterLock(lock_fd_, generation_gc_lock_fd_);
}

}  // namespace strategos::map
