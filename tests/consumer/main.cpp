/**
 * \file tests/consumer/main.cpp
 * \brief The example of README.md as a whole program: `consumer SCENE.glb`.
 *
 * SPDX-License-Identifier: MIT
 *
 * \copyright Copyright (c) 2026 Bartlomiej Mucha <shadobadev@gmail.com>
 */

#include <glbsketch/drawing.hpp>

#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <span>
#include <vector>

int main(int count, char** words)
{
    std::ifstream           file(count > 1 ? words[1] : "", std::ios::binary);
    const std::vector<char> held((std::istreambuf_iterator<char>(file)), {});
    const auto              bytes = std::as_bytes(std::span(held));

    try {
        const auto scene = glbsketch::Scene::read(bytes);

        glbsketch::Shot shot = glbsketch::startingShot(scene, glbsketch::Start::EyeLevel, 16 / 9.f);
        shot.camera          = glbsketch::turned(glbsketch::walked(shot.camera, 0, 0.5f, 0), 0, -5);
        shot.versions        = {{"door", "open"}};

        const auto drawing = glbsketch::draw(scene, shot, {.width = 1600, .height = 900});
        std::cout << drawing->ink.size() << " pixels\n";
    } catch (const glbsketch::SceneError& e) {
        std::cout << e.what() << '\n';
    }
}
