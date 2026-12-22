#include "strategos/map/province_hit_tester.hpp"
#include "strategos/map/map_dataset.hpp"

#include <cstdlib>
#include <iostream>
#include <vector>

int main() {
    using namespace strategos::map;
    const std::vector<ProvinceRecord> provinces{
        {0, 1, 0, 1, 0, 0}, {1, 1, 1, 1, 0, 0}
    };
    const std::vector<ProvinceId> adjacency{1, 0};
    const std::vector<TerrainDefinition> terrains{{0, 100, 0, 0, 0x669966FFU}};
    const std::vector<ProvinceShape> shapes{{0, 0, 1, 0}, {1, 1, 1, 0}};
    const std::vector<PolygonRing> rings{{0, 4, 0}, {4, 4, 0}};
    const std::vector<MapPoint> vertices{
        {0,0},{1,0},{1,1},{0,1}, {1,0},{2,0},{2,1},{1,1}
    };
    MapDataset dataset;
    if (!dataset.Load(provinces, adjacency, terrains, shapes, rings, vertices).ok())
        return EXIT_FAILURE;
    ProvinceHitTester tester;
    if (!tester.Build(dataset)) return EXIT_FAILURE;
    ProvinceId found = 999;
    if (!tester.HitTest(dataset, 0.5F, 0.5F, found) || found != 0) {
        std::cerr << "left province hit test failed\n";
        return EXIT_FAILURE;
    }
    if (!tester.HitTest(dataset, 1.5F, 0.5F, found) || found != 1) {
        std::cerr << "right province hit test failed\n";
        return EXIT_FAILURE;
    }
    if (tester.HitTest(dataset, 2.5F, 0.5F, found)) {
        std::cerr << "outside-map hit test unexpectedly selected a province\n";
        return EXIT_FAILURE;
    }
    std::cout << "Province hit testing passed.\n";
    return EXIT_SUCCESS;
}
