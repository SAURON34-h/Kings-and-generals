#include "strategos/map/posix_atomic_layer_package_sink.hpp"

#include "strategos/map/map_layer_catalog_reader.hpp"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>

#include <fcntl.h>
#include <unistd.h>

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
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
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
}  // namespace

PosixAtomicLayerPackageSink::PosixAtomicLayerPackageSink(std::filesystem::path package_root)
    : root_(std::move(package_root)), active_pointer_(root_ / "active.stglayer") {}

PosixAtomicLayerPackageSink::~PosixAtomicLayerPackageSink() { Abort(); }

bool PosixAtomicLayerPackageSink::Begin() noexcept {
    if (begun_ || root_.empty()) return false;
    std::error_code error;
    std::filesystem::create_directories(root_ / "packages", error);
    if (error) return false;

    for (unsigned attempt = 0; attempt < 16U; ++attempt) {
        generation_id_ = MakeGenerationId();
        staging_directory_ = root_ / (".staging-" + generation_id_);
        package_directory_ = root_ / "packages" / generation_id_;
        temporary_pointer_ = root_ / (".active-" + generation_id_ + ".tmp");
        if (std::filesystem::create_directory(staging_directory_, error)) {
            begun_ = true;
            package_directory_published_ = false;
            committed_ = false;
            return true;
        }
        if (error && error != std::errc::file_exists) return false;
        error.clear();
    }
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

    {
        std::ofstream pointer(temporary_pointer_, std::ios::binary | std::ios::out | std::ios::trunc);
        if (!pointer) return false;
        pointer << generation_id_ << '\n';
        pointer.flush();
        if (!pointer.good()) return false;
    }
    if (!SyncFile(temporary_pointer_)) return false;

    // POSIX rename replaces an existing regular file atomically when both paths
    // are on the same filesystem. Both paths live directly under package_root.
    std::filesystem::rename(temporary_pointer_, active_pointer_, error);
    if (error) return false;
    committed_ = true;
    begun_ = false;
    (void)SyncDirectory(root_);  // Best-effort directory durability after atomic visibility.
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
}

}  // namespace strategos::map
