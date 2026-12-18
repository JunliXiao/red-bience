#include "scenes/scenes.h"

#include "scenes/factories.h"

std::vector<std::unique_ptr<Scene>> makeAllScenes(Wind& wind) {
    std::vector<std::unique_ptr<Scene>> scenes;
    scenes.push_back(makeMatrixScene());
    scenes.push_back(makeRainScene(wind));
    scenes.push_back(makeSnowScene(wind));
    return scenes;
}
