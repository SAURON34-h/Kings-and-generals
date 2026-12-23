#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace strategos::map {
using Sha256Digest = std::array<std::byte, 32>;

/** Incremental SHA-256 with fixed-size internal storage and no heap allocation. */
class Sha256Hasher final {
public:
    [[nodiscard]] bool Update(std::span<const std::byte> bytes) noexcept;
    [[nodiscard]] bool Finalize(Sha256Digest& digest) noexcept;

private:
    void Transform(const std::byte* block) noexcept;
    std::array<std::uint32_t, 8> state_{0x6A09E667U,0xBB67AE85U,0x3C6EF372U,0xA54FF53AU,0x510E527FU,0x9B05688CU,0x1F83D9ABU,0x5BE0CD19U};
    std::array<std::byte, 64> buffer_{};
    std::uint64_t total_bytes_ = 0;
    std::size_t buffered_bytes_ = 0;
    bool finalized_ = false;
};

[[nodiscard]] Sha256Digest ComputeSha256(std::span<const std::byte> bytes) noexcept;
[[nodiscard]] bool Sha256DigestsEqual(const Sha256Digest& left, const Sha256Digest& right) noexcept;
[[nodiscard]] bool VerifySha256(std::span<const std::byte> bytes, const Sha256Digest& expected) noexcept;

}  // namespace strategos::map
