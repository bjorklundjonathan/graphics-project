#pragma once

#include "swVec3.h"

namespace sw {

class Material {
  public:
    Material() = default;
    // color, reflectivity, transparency, refractiveIndex, subsurface, subsurfaceColor, specularProbability, smoothness
    Material(const Vec3 &c, float r = 0, float t = 0, float i = 1, float specularProb = 0.0f, float smoothness = 0.0f)
      : color{c}, reflectivity(r), transparency(t), refractiveIndex(i), specularProbability(specularProb), smoothness(smoothness) {}

  public:
    Vec3 color;
    float reflectivity{0.0f};
    float transparency{0.0f};
    float refractiveIndex{1.0f};
    float sssDensity{0.0f};
    float specularProbability{0.0f};
    float smoothness{0.0f};
};

} // namespace sw
