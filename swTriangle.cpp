#include "swTriangle.h"

namespace sw {

bool Triangle::intersect(const Ray &r, Intersection &isect) const {
    // Möller–Trumbore ray-triangle intersection algorithm
    const float EPSILON = 1e-8f;
    
    Vec3 v0 = vertices[0];
    Vec3 v1 = vertices[1];
    Vec3 v2 = vertices[2];
    
    Vec3 edge1 = v1 - v0;
    Vec3 edge2 = v2 - v0;
    
    Vec3 h = r.dir % edge2;
    float a = edge1 * h;

    if (std::abs(a) < EPSILON) return false;
    
    float f = 1.0f / a;
    Vec3 s = r.orig - v0;
    float u = f * (s * h);
    
    if (u < 0.0f || u > 1.0f) return false;
    
    Vec3 q = s % edge1;
    float v = f * (r.dir * q);
    
    if (v < 0.0f || u + v > 1.0f) return false;
    
    float t = f * (edge2 * q);
    
    if (t < r.minT || t > r.maxT) return false;
    
    Vec3 normal = edge1 % edge2;
    normal.normalize();
    
    isect.hitT = t;
    isect.position = r.orig + t * r.dir;
    isect.normal = normal;
    isect.frontFacing = ((-r.dir) * normal) > 0.0f;
    if (!isect.frontFacing) isect.normal = -isect.normal;
    isect.material = material;
    isect.ray = r;
    
    return true;
}

} // namespace sw
