#pragma once
#include "strategos/map/map_layer_descriptor.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
namespace strategos::map {
struct LayerMemoryBudget final { MapLayerKind kind=MapLayerKind::Province; std::size_t cpu_cache_bytes=0,gpu_cache_bytes=0,staging_bytes=0; };
struct MapMemoryBudgetPlan final { std::size_t total_cpu_cache_bytes=0,total_gpu_cache_bytes=0,total_staging_bytes=0; std::array<LayerMemoryBudget,kMapLayerCount> layers{}; };
enum class MapRuntimeContractError : std::uint8_t { None=0,UnknownLayerKind,DuplicateLayerBudget,MissingLayerBudget,BudgetArithmeticOverflow,LayerBudgetsExceedGlobalCap };
struct MapRuntimeContractResult final { MapRuntimeContractError error=MapRuntimeContractError::None; [[nodiscard]] bool ok() const noexcept{return error==MapRuntimeContractError::None;} };
[[nodiscard]] MapRuntimeContractResult ValidateMapMemoryBudgetPlan(const MapMemoryBudgetPlan&) noexcept;
enum class MapRenderPass : std::uint8_t { ProvinceBase, ElevationRelief, TerrainSurface, TopologyOverlay, ProvinceBorders, PoliticalOverlay };
inline constexpr std::size_t kMapRenderPassCount = 6;
enum class MapLayerRuntimeState : std::uint8_t { Unloaded=0,Loading=1,Ready=2,Failed=3,Evicted=4 };
[[nodiscard]] bool CanTransitionMapLayer(MapLayerRuntimeState,MapLayerRuntimeState) noexcept;
class MapLayerVisibility final { public: MapLayerVisibility() noexcept; [[nodiscard]] bool SetVisible(MapLayerKind,bool) noexcept; [[nodiscard]] bool IsVisible(MapLayerKind) const noexcept; private: std::array<bool,kMapLayerCount> visible_{}; };
[[nodiscard]] std::array<MapRenderPass,kMapRenderPassCount> MapRenderPassOrder() noexcept;
[[nodiscard]] std::size_t BuildMapLayerRenderSchedule(const MapLayerVisibility&,std::array<MapRenderPass,kMapRenderPassCount>&) noexcept;
}
