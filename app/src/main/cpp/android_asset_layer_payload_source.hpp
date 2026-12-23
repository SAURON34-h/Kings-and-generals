#pragma once

#include "strategos/map/layer_package_preflight.hpp"

#include <android/asset_manager.h>

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace strategos::android {

class AndroidAssetLayerPayloadSource final : public map::LayerPayloadSource {
public:
    AndroidAssetLayerPayloadSource(AAssetManager* manager, std::string asset_root);
    ~AndroidAssetLayerPayloadSource() override;

    AndroidAssetLayerPayloadSource(const AndroidAssetLayerPayloadSource&) = delete;
    AndroidAssetLayerPayloadSource& operator=(const AndroidAssetLayerPayloadSource&) = delete;

    [[nodiscard]] map::LayerPayloadStream* Open(std::string_view safe_relative_path) noexcept override;
    void Close(map::LayerPayloadStream& stream) noexcept override;

private:
    class Stream final : public map::LayerPayloadStream {
    public:
        void Attach(AAsset* asset) noexcept;
        void Detach() noexcept;
        [[nodiscard]] bool attached() const noexcept { return asset_ != nullptr; }
        [[nodiscard]] map::LayerPayloadReadStatus Read(
            std::span<std::byte> destination, std::size_t& bytes_read) noexcept override;
    private:
        AAsset* asset_ = nullptr;
    };

    AAssetManager* manager_ = nullptr; // Borrowed from the Java AssetManager for this call.
    std::string asset_root_;
    Stream stream_;
};

} // namespace strategos::android
