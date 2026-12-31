// Draw one retail model in a fixed camera for skinning and clip reviews.
#include "held.hpp"
#include "motion.hpp"
#include "raster.hpp"
#include <fstream>
#include <iostream>
using namespace bhd;
int main(int argc, char **argv) {
    if (argc != 6 && argc != 7) {
        std::cerr << "Usage: inspect_rig GAME MODEL CLIP TIME OUT.ppm [PRIMARY]\n";
        return 2;
    }
    auto rig = loadRig(argv[1], argv[2]);
    auto clip = loadMotion(argv[1], argv[3]);
    auto pose = clip.sample(rig, std::stod(argv[4]));
    if (pose.empty())
        return 1;
    auto triangles = rig.pose(pose);
    if (argc == 7)
        Held(argv[1], argv[6]).append(triangles, rig, pose);
    constexpr int w = 384, h = 572;
    std::vector<uint32_t> pixels(w * h, 0x66747a);
    std::vector<float> depths(w * h);
    // The seated poses use the seat plane as their origin.
    double y = rig.bones[0].pivot.y + pose[0].offset.y;
    Raster r{w,          h,         940., h * .5, pixels.data(), depths.data(), {0, 0, y - .09},
             {-1, 0, 0}, {0, -1, 0}};
    Instance actor{0, 0, {0, -3.9, 0}, .8660254, .5, 2, {}};
    for (auto &tri : triangles) {
        tri.a = actor.point(tri.a);
        tri.b = actor.point(tri.b);
        tri.c = actor.point(tri.c);
        r.draw(tri);
    }
    std::ofstream file(argv[5], std::ios::binary);
    file << "P6\n" << w << " " << h << "\n255\n";
    for (auto pixel : pixels)
        for (int shift : {16, 8, 0})
            file.put(char(pixel >> shift));
    file.close();
    return !file;
}
