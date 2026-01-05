#include "swIntersection.h"

namespace sw {

Ray Intersection::getShadowRay(const Vec3 &lightPos) {
    Vec3 L = lightPos - position;
    float tMax = sqrt(L * L);
    return Ray(position, L.normalize(), 0.01f, tMax);
}

Ray Intersection::getReflectedRay(void) {
    Vec3 N = normal;
    const Vec3 D = ray.dir;

    // TODO: Implement reflection
    // -------------------
    Vec3 R = D - N * 2.0f * (D * N);
    // -------------------

    return Ray(position, R.normalize(), 0.01f, FLT_MAX);
}

Ray Intersection::getRefractedRay(void) {
    const Vec3 &D = ray.dir;
    Vec3 N = -normal;
    float eta = 1.0f / material.refractiveIndex;
    if (!frontFacing) eta = 1.0f / eta; // Inside material.

    // TODO: Implement refraction
    // -------------------
    float disc = 1.0f - std::pow(eta, 2) * (1.0f - std::pow(N * D, 2));
    Vec3 muTerm = eta * (D - (N * D) * N);
    Vec3 R = std::sqrt(disc) * N + muTerm ;
    // -------------------

    return Ray(position, R.normalize(), 0.01f, FLT_MAX);
}
    

} // namespace sw
