#include "scenes/scenes.h"

#include "scenes/factories.h"

std::vector<std::unique_ptr<Scene>> makeAllScenes(Wind& wind, const Density& density) {
    std::vector<std::unique_ptr<Scene>> scenes;
    scenes.push_back(makeMatrixScene(density));
    scenes.push_back(makeRainScene(wind, density));
    scenes.push_back(makeSnowScene(wind, density));
    return scenes;
}
