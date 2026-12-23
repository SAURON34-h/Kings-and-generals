#include "android_asset_layer_payload_source.hpp"

#include "strategos/map/map_layer_catalog_reader.hpp"

#include <android/asset_manager.h>

#include <cstddef>
#include <string>
#include <utility>

namespace strategos::android {

void AndroidAssetLayerPayloadSource::Stream::Attach(AAsset* asset) noexcept {
    asset_ = asset;
}

void AndroidAssetLayerPayloadSource::Stream::Detach() noexcept {
    if (asset_ != nullptr) {
        AAsset_close(asset_);
        asset_ = nullptr;
    }
}

map::LayerPayloadReadStatus AndroidAssetLayerPayloadSource::Stream::Read(
    const std::span<std::byte> destination, std::size_t& bytes_read) noexcept {
    bytes_read = 0U;
    if (asset_ == nullptr || destination.empty()) {
        return map::LayerPayloadReadStatus::kError;
    }
    const int count = AAsset_read(asset_, destination.data(), destination.size());
    if (count < 0) {
        return map::LayerPayloadReadStatus::kError;
    }
    if (count == 0) {
        return map::LayerPayloadReadStatus::kEnd;
    }
    bytes_read = static_cast<std::size_t>(count);
    return map::LayerPayloadReadStatus::kData;
}

AndroidAssetLayerPayloadSource::AndroidAssetLayerPayloadSource(
    AAssetManager* manager, std::string asset_root)
    : manager_(manager), asset_root_(std::move(asset_root)) {
    while (!asset_root_.empty() && asset_root_.back() == '/') {
        asset_root_.pop_back();
    }
}

AndroidAssetLayerPayloadSource::~AndroidAssetLayerPayloadSource() {
    stream_.Detach();
}

map::LayerPayloadStream* AndroidAssetLayerPayloadSource::Open(
    const std::string_view safe_relative_path) noexcept {
    if (manager_ == nullptr || stream_.asset_ != nullptr ||
        !map::IsSafeLayerRelativePath(safe_relative_path) ||
        !map::IsSafeLayerRelativePath(asset_root_)) {
        return nullptr;
    }
    try {
        std::string full_path;
        full_path.reserve(asset_root_.size() + 1U + safe_relative_path.size());
        full_path.append(asset_root_);
        full_path.push_back('/');
        full_path.append(safe_relative_path);
        AAsset* asset = AAssetManager_open(manager_, full_path.c_str(), AASSET_MODE_STREAMING);
        if (asset == nullptr) {
            return nullptr;
        }
        stream_.Attach(asset);
        return &stream_;
    } catch (...) {
        return nullptr;
    }
}

void AndroidAssetLayerPayloadSource::Close(map::LayerPayloadStream& stream) noexcept {
    if (&stream == &stream_) {
        stream_.Detach();
    }
}

} // namespace strategos::android
