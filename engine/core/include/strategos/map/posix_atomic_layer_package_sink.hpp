#pragma once

#include "strategos/map/layer_package_publisher.hpp"

#include <filesystem>
#include <fstream>
#include <string>

namespace strategos::map {

/**
 * Host POSIX sink for offline package compilation.
 *
 * Each package is written into a private staging directory, renamed to an immutable
 * generation directory, then made active by atomically replacing a small pointer file.
 * Readers and publishers coordinate with a shared generation-GC lock. Each generation
 * carries a reader-lease lock; GC may remove only inactive generations with no readers.
 * Writers are serialized with a non-blocking publisher lock; abandoned staging
 * directories and pointer temporaries are cleaned only while that lock is held.
 */
class PosixAtomicLayerPackageSink final : public LayerPackageTransactionSink {
public:
    explicit PosixAtomicLayerPackageSink(std::filesystem::path package_root);
    ~PosixAtomicLayerPackageSink() override;

    PosixAtomicLayerPackageSink(const PosixAtomicLayerPackageSink&) = delete;
    PosixAtomicLayerPackageSink& operator=(const PosixAtomicLayerPackageSink&) = delete;

    [[nodiscard]] bool Begin() noexcept override;
    [[nodiscard]] bool BeginFile(std::string_view safe_relative_path) noexcept override;
    [[nodiscard]] bool WriteFileChunk(std::span<const std::byte> bytes) noexcept override;
    [[nodiscard]] bool EndFile() noexcept override;
    void CancelFile() noexcept override;
    [[nodiscard]] bool CommitAtomically() noexcept override;
    void Abort() noexcept override;

private:
    std::filesystem::path root_;
    std::filesystem::path staging_directory_;
    std::filesystem::path package_directory_;
    std::filesystem::path active_pointer_;
    std::filesystem::path temporary_pointer_;
    std::filesystem::path current_file_path_;
    std::ofstream current_file_;
    std::string generation_id_;
    int lock_fd_ = -1;
    int generation_gc_lock_fd_ = -1;
    bool begun_ = false;
    bool package_directory_published_ = false;
    bool committed_ = false;
};

}  // namespace strategos::map
