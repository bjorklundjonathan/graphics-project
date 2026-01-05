#version 330 core

out vec4 FragColor;
in vec2 TexCoord;


// Uniforms
uniform vec3 cameraPos;
uniform vec3 cameraLookAt;
uniform vec3 cameraUp;
uniform float cameraFov;
uniform vec2 resolution;
uniform int frameCount;
uniform vec3 lightPos;
uniform int maxDepth;
uniform sampler2D prevFrameTex;
uniform int accumulationMode; // 0 = display, 1 = accumulate
uniform int accumulationSamples;

// Random number generation
uint rngState;
uint newState = 123456789u;

float pi = 3.14159265;

// Rectangular area light
vec3 lightNormal = vec3(0, -1, 0);  // Points downward
vec3 lightTangent = vec3(1, 0, 0);
vec3 lightBitangent = vec3(0, 0, 1);
float lightWidth = 1.0;
float lightHeight = 1.0;
float lightIntensity = 50.0;
float lightEmission = 10.0;

const int numSpheres = 10;
vec3 sphereCoords[numSpheres];

uint pcg_hash(uint seed) {
    uint state = seed * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

float randomFloat() {
    rngState = pcg_hash(rngState);
    return float(rngState) / 4294967296.0;
}

float newRandomFloat() {
    newState = newState * 16564525u + 1013904223u;
    return float(newState) / 4294967296.0;
}

vec3 randomOnHemisphere(vec3 normal) {
    float r1 = randomFloat();
    float r2 = randomFloat();
    float r = sqrt(r1);
    float theta = 2.0 * pi * r2;
    
    float x = r * cos(theta);
    float y = r * sin(theta);
    float z = sqrt(max(0.0, 1.0 - r1));
    
    // Create tangent space
    vec3 tangent = abs(normal.x) > 0.1 ? vec3(0, 1, 0) : vec3(1, 0, 0);
    tangent = normalize(cross(tangent, normal));
    vec3 bitangent = cross(normal, tangent);
    
    return normalize(tangent * x + bitangent * y + normal * z);
}

vec3 randomPointOnRectangle(vec3 center, vec3 lightTangent, vec3 lightBitangent, float lightWidth, float lightHeight) {
    float s = (randomFloat() - 0.5) * lightWidth;
    float t = (randomFloat() - 0.5) * lightHeight;
    return center + lightTangent * s + lightBitangent * t;
}

float fresnelReflectance(float cosThetaI, float ior) {
    float r0 = (1.0 - ior) / (1.0 + ior);
    r0 = r0 * r0;
    return r0 + (1.0 - r0) * pow(1.0 - cosThetaI, 5.0);
}

void initCoords(int numSpheres) {
    for (int i = 0; i < numSpheres; i++) {
        float x = (newRandomFloat() - 0.5) * 8.0;
        float y = -0.5;
        float z = (newRandomFloat() - 0.5) * 8.0;
        sphereCoords[i] = vec3(x, y, z);
    }
}

// Material structure
struct Material {
    vec3 color;
    float reflectivity;
    float transparency;
    float ior;
    float specularProbability;
    float smoothness;
    vec3 emission;
};

// Ray structure
struct Ray {
    vec3 org;
    vec3 dir;
    float minT;
    float maxT;
};

// Intersection structure
struct Intersection {
    bool hit;
    float t;
    vec3 position;
    vec3 normal;
    Material material;
    bool frontfacing;
    Ray ray;
};

struct Sphere {
    vec3 center;
    float radius;
    Material material;
};

Intersection intersectSphere(Ray ray, vec3 center, float radius, Material mat) {
    Intersection isect;
    isect.hit = false;
    vec3 o = ray.org - center;
    vec3 d = ray.dir;

    float a = dot(d, d);
    float b = 2.0 * dot(o, d);
    float c = dot(o, o) - radius * radius;

    //solve quadratic equation
    float discr = b * b - 4.0 * a * c;
    if (discr < 0.0) return isect;
    float t0 = (-b - sqrt(discr)) / (2.0 * a);
    float t1 = (-b + sqrt(discr)) / (2.0 * a);
    //float t = (-b - sqrt(discriminant)) / (2.0 * a);
    
    if (t0 > ray.maxT || t1 < ray.minT ) {
        return isect; //sphere before/after ray
        //t = (-b + sqrt(discr)) / (2.0 * a);
        //if (t < ray.minT || t > ray.maxT) return isect;
    }
    if (t0 < ray.minT && t1 > ray.maxT) {
        return isect; // ray inside sphere
    }
    float t = t0;
    if (t < ray.minT) {
        t = t1;
    }
    isect.hit = true;
    isect.t = t;
    isect.position = o + d * t + center;
    //isect.normal = normalize(isect.position - center);
    isect.normal = normalize((o + d * t) * (1.0 / radius));
    isect.frontfacing = dot(-d, isect.normal) > 0.0;
    if (!isect.frontfacing) {
        isect.normal = -isect.normal;
    }
    isect.material = mat;
    isect.ray = ray;
    
    return isect;
}

Intersection intersectTriangle(Ray ray, vec3 v0, vec3 v1, vec3 v2, Material mat) {
    Intersection isect;
    isect.hit = false;

    const float EPSILON = 1e-8;

    vec3 edge1 = v1 - v0;
    vec3 edge2 = v2 - v0;

    vec3 h = cross(ray.dir, edge2);
    float a = dot(edge1, h);

    // Ray is parallel to triangle
    if (abs(a) < EPSILON) return isect;

    float f = 1.0 / a;
    vec3 s = ray.org - v0;
    float u = f * dot(s, h);

    // Intersection outside of triangle
    if (u < 0.0 || u > 1.0) return isect;

    vec3 q = cross(s, edge1);
    float v = f * dot(ray.dir, q);

    // Intersection outside of triangle
    if (v < 0.0 || u + v > 1.0) return isect;

    float t = f * dot(edge2, q);

    // Check if t is within ray bounds
    if (t < ray.minT || t > ray.maxT) return isect;

    vec3 normal = normalize(cross(edge1, edge2));

    isect.hit = true;
    isect.t = t;
    isect.position = ray.org + ray.dir * t;
    isect.normal = normal;

    bool frontfacing = dot(-ray.dir, isect.normal) > 0.0;
    if (!frontfacing) {
        isect.normal = -isect.normal;
    }
    isect.material = mat;
    isect.ray = ray;
    isect.frontfacing = frontfacing;

    return isect;
}

Intersection intersectScene(Ray ray) {
    Intersection closest;
    closest.hit = false;
    closest.t = 1e10;

    // Define materials
    Material whiteDiffuse = Material(
        vec3(1.0, 1.0, 1.0),
        0.0,
        0.0,
        1.0,
        0.0,
        0.0,
        vec3(0.0)
    );

    Material glass = Material(
        vec3(1.0, 1.0, 1.0),
        0.0,
        1.0,
        1.5,
        1.0,
        1.0,
        vec3(0.0)
    );

    Material hollow = Material(
        vec3(1.0, 1.0, 1.0),
        0.0,
        1.0,
        1.0,
        1.0,
        1.0,
        vec3(0.0)
    );

    Material greenDiffuse = Material(
        vec3(0.1, 0.7, 0.1),
        0.0,
        0.0,
        1.0,
        0.0,
        0.0,
        vec3(0.0)
    );

    Material redDiffuse = Material(
        vec3(0.7, 0.1, 0.1),
        0.0,
        0.0,
        1.0,
        0.0,
        0.0,
        vec3(0.0)
    );

    Material blueDiffuse = Material(
        vec3(0.1, 0.1, 1.0),
        0.0,
        0.0,
        1.0,
        0.0,
        1.0,
        vec3(0.0)
    );

    Material purpleDiffuse = Material(
        vec3(0.5, 0.1, 0.9),
        0.0,
        0.0,
        1.0,
        0.0,
        1.0,
        vec3(0.0)
    );

    Material pinkDiffuse = Material(
        vec3(0.9, 0.1, 0.5),
        0.0,
        0.0,
        1.0,
        0.0,
        1.0,
        vec3(0.0)
    );

    Material orangeDiffuse = Material(
        vec3(0.9, 0.5, 0.0),
        0.0,
        0.0,
        1.0,
        0.0,
        1.0,
        vec3(0.0)
    );

    Material yellowDiffuse = Material(
        vec3(0.9, 0.9, 0.1),
        0.0,
        0.0,
        1.0,
        0.0,
        1.0,
        vec3(0.0)
    );

    Material cyanDiffuse = Material(
        vec3(0.1, 0.5, 0.7),
        0.0,
        0.0,
        1.0,
        0.0,
        1.0,
        vec3(0.0)
    );

    Material mirror = Material(
        vec3(1.0, 1.0, 1.0),
        1.0,
        0.0,
        1.0,
        0.0,
        0.0,
        vec3(0.0)
    );

    Material metal = Material(
        vec3(0.6, 0.6, 0.6),
        0.0,
        0.0,
        1.0,
        0.8,
        0.6,
        vec3(0.0)
    );

    Material emissive = Material(
        vec3(1.0, 1.0, 1.0),
        0.0,
        0.0,
        1.0,
        0.0,
        0.0,
        vec3(lightEmission)
    );

    Material materials[13] = Material[](
        greenDiffuse,
        redDiffuse,
        blueDiffuse,
        mirror,
        metal,
        glass,
        purpleDiffuse,
        pinkDiffuse,
        orangeDiffuse,
        yellowDiffuse,
        cyanDiffuse,
        whiteDiffuse,
        hollow
    );

    Intersection isect;

    const int numSpheres = 30;
    Sphere spheres[numSpheres];

    spheres[0]  = Sphere(vec3(0,    0, 0),      1.0, hollow);
    spheres[1]  = Sphere(vec3(2,    1, 0),      1.0, metal);
    spheres[2]  = Sphere(vec3(-2,   0, 0),      1.0, glass);
    spheres[3]  = Sphere(vec3(-2,   2, 0),      0.8, mirror);
    spheres[4]  = Sphere(vec3(0,    2, -3),     2.0, whiteDiffuse);
    spheres[5]  = Sphere(vec3(-2,   -0.7, -4),   0.3, purpleDiffuse);
    spheres[6]  = Sphere(vec3(-2,   -0.7, -3),   0.3, orangeDiffuse);
    spheres[7]  = Sphere(vec3(-1.5,    -0.7, 4),   0.3, pinkDiffuse);
    spheres[8]  = Sphere(vec3(4,    -0.7, -5),   0.3, yellowDiffuse);
    spheres[9]  = Sphere(vec3(1,    -0.7, -2),   0.3, glass);
    spheres[10] = Sphere(vec3(3,    -0.7, 2),    0.3, blueDiffuse);
    spheres[11] = Sphere(vec3(-3,   -0.7, 3),    0.3, redDiffuse);
    spheres[12] = Sphere(vec3(0.5,    -0.7, 5),    0.3, orangeDiffuse);
    spheres[13] = Sphere(vec3(-3,   -0.7, -1),   0.3, mirror);
    spheres[14] = Sphere(vec3(1,    -0.7, 3),    0.3, glass);
    spheres[15] = Sphere(vec3(3,    -0.7, 0),    0.3, greenDiffuse);
    spheres[16] = Sphere(vec3(-1,   -0.7, -4),   0.3, pinkDiffuse);
    spheres[17] = Sphere(vec3(2,    -0.7, 4),    0.3, mirror);
    spheres[18] = Sphere(vec3(-3,   -0.7, -2),   0.3, yellowDiffuse);
    spheres[19] = Sphere(vec3(-0.8,    -0.7, 1.2),   0.3, cyanDiffuse);
    spheres[20] = Sphere(vec3(4,    -0.7, 4),    0.3, metal);
    spheres[21] = Sphere(vec3(-4,   -0.7, 4),    0.3, glass);
    spheres[22] = Sphere(vec3(4,    -0.7, -4),   0.3, purpleDiffuse);
    spheres[23] = Sphere(vec3(-4,   -0.7, -4),   0.3, orangeDiffuse);
    spheres[24] = Sphere(vec3(0,    -0.7, -6),   0.3, pinkDiffuse);
    spheres[25] = Sphere(vec3(0,    -0.7, 6),    0.3, yellowDiffuse);
    spheres[26] = Sphere(vec3(5,    -0.7, 0),    0.3, cyanDiffuse);
    spheres[27] = Sphere(vec3(-5,   -0.7, 0),    0.3, greenDiffuse);
    spheres[28] = Sphere(vec3(0,    -0.5, 2),    0.51, glass);
    spheres[29] = Sphere(vec3(-2,    -0.7, 6),      0.3, glass);

    // Scene: spheres
    /*
    isect = intersectSphere(ray, vec3(0, 0, 0), 1.0, greenDiffuse);
    if (isect.hit && isect.t < closest.t) closest = isect;

    isect = intersectSphere(ray, vec3(2, 1, 0), 1.0, metal);
    if (isect.hit && isect.t < closest.t) closest = isect;

    isect = intersectSphere(ray, vec3(-2, 0, 0), 1.0, glass);
    if (isect.hit && isect.t < closest.t) closest = isect;

    isect = intersectSphere(ray, vec3(-2, 2, 0), 0.8, hollow);
    if (isect.hit && isect.t < closest.t) closest = isect;

    isect = intersectSphere(ray, vec3(0, 2, -3), 2.0, mirror);
    if (isect.hit && isect.t < closest.t) closest = isect;
    */

    for (int i = 0; i < numSpheres; i++) {
        isect = intersectSphere(ray, spheres[i].center, spheres[i].radius, spheres[i].material);
        if (isect.hit && isect.t < closest.t) closest = isect;
    }

    // Floor
    float floorSize = 20.0;
    isect = intersectTriangle(
        ray,
        vec3(-1, -1.01, 1) * vec3(floorSize, 1.0, floorSize),
        vec3(1, -1.01, 1) * vec3(floorSize, 1.0, floorSize),
        vec3(1, -1.01, -1) * vec3(floorSize, 1.0, floorSize),
        whiteDiffuse
    );
    if (isect.hit && isect.t < closest.t) closest = isect;

    isect = intersectTriangle(
        ray,
        vec3(1, -1.01, -1) * vec3(floorSize, 1.0, floorSize),
        vec3(-1, -1.01, -1) * vec3(floorSize, 1.0, floorSize),
        vec3(-1, -1.01, 1) * vec3(floorSize, 1.0, floorSize),
        whiteDiffuse
    );
    if (isect.hit && isect.t < closest.t) closest = isect;

    // Roof
    isect = intersectTriangle(
        ray,
        vec3(-1, 10, 1) * vec3(floorSize, 1.0, floorSize),
        vec3(1, 10, 1) * vec3(floorSize, 1.0, floorSize),
        vec3(1, 10, -1) * vec3(floorSize, 1.0, floorSize),
        whiteDiffuse
    );
    if (isect.hit && isect.t < closest.t) closest = isect;

    isect = intersectTriangle(
        ray,
        vec3(1, 10, -1) * vec3(floorSize, 1.0, floorSize),
        vec3(-1, 10, -1) * vec3(floorSize, 1.0, floorSize),
        vec3(-1, 10, 1) * vec3(floorSize, 1.0, floorSize),
        whiteDiffuse
    );
    if (isect.hit && isect.t < closest.t) closest = isect;

    // Back wall
    isect = intersectTriangle(
        ray,
        vec3(-1, -1, -8) * vec3(floorSize, floorSize, 1.0),
        vec3(1, -1, -8) * vec3(floorSize, floorSize, 1.0),
        vec3(1, 1, -8) * vec3(floorSize, floorSize, 1.0),
        whiteDiffuse
    );
    if (isect.hit && isect.t < closest.t) closest = isect;
    isect = intersectTriangle(
        ray,
        vec3(1, 1, -8) * vec3(floorSize, floorSize, 1.0),
        vec3(-1, 1, -8) * vec3(floorSize, floorSize, 1.0),
        vec3(-1, -1, -8) * vec3(floorSize, floorSize, 1.0),
        whiteDiffuse
    );
    if (isect.hit && isect.t < closest.t) closest = isect;

    // Left wall
    isect = intersectTriangle(
        ray,
        vec3(-5, -1, 1) * vec3(1.0, floorSize, floorSize),
        vec3(-5, -1, -1) * vec3(1.0, floorSize, floorSize),
        vec3(-5, 1, -1) * vec3(1.0, floorSize, floorSize),
        redDiffuse
    );
    if (isect.hit && isect.t < closest.t) closest = isect;
    isect = intersectTriangle(
        ray,
        vec3(-5, 1, -1) * vec3(1.0, floorSize, floorSize),
        vec3(-5, 1, 1) * vec3(1.0, floorSize, floorSize),
        vec3(-5, -1, 1) * vec3(1.0, floorSize, floorSize),
        redDiffuse
    );
    if (isect.hit && isect.t < closest.t) closest = isect;

    // Right wall
    isect = intersectTriangle(
        ray,
        vec3(5, -1, -1) * vec3(1.0, floorSize, floorSize),
        vec3(5, -1, 1) * vec3(1.0, floorSize, floorSize),
        vec3(5, 1, 1) * vec3(1.0, floorSize, floorSize),
        greenDiffuse
    );
    if (isect.hit && isect.t < closest.t) closest = isect;
    isect = intersectTriangle(
        ray,
        vec3(5, 1, 1) * vec3(1.0, floorSize, floorSize),
        vec3(5, 1, -1) * vec3(1.0, floorSize, floorSize),
        vec3(5, -1, -1) * vec3(1.0, floorSize, floorSize),
        greenDiffuse
    );
    if (isect.hit && isect.t < closest.t) closest = isect;

    vec3 v0 = lightPos + lightTangent * lightWidth * 0.5 + lightBitangent * lightHeight * 0.5;
    vec3 v1 = lightPos - lightTangent * lightWidth * 0.5 + lightBitangent * lightHeight * 0.5;
    vec3 v2 = lightPos - lightTangent * lightWidth * 0.5 - lightBitangent * lightHeight * 0.5;
    vec3 v3 = lightPos + lightTangent * lightWidth * 0.5 - lightBitangent * lightHeight * 0.5;

    isect = intersectTriangle(ray, v0, v1, v2, emissive);
    if (isect.hit && isect.t < closest.t) closest = isect;
    isect = intersectTriangle(ray, v0, v2, v3, emissive);
    if (isect.hit && isect.t < closest.t) closest = isect;
    
    return closest;
}

vec3 traceRay(Ray ray, int maxDepth) {
    vec3 color = vec3(0.0);
    vec3 throughput = vec3(1.0);
    float epsilon = 1e-3;

    for (int depth = 0; depth < maxDepth; depth++) {
        Intersection isect = intersectScene(ray);
        
        if (!isect.hit) {
            // Background color
            float t = 0.5 * (ray.dir.y + 1.0);
            vec3 bgColor = mix(vec3(1.0, 1.0, 1.0), vec3(0.5, 0.7, 1.0), t);
            color += throughput * bgColor;
            break;
        }

        color += throughput * isect.material.emission;

        if (length(isect.material.emission) > 0.0) {
            break; // Light source, terminate
        }

        // Refraction
        if (isect.material.transparency > 0.0) {
            // use Fresnel equations to decide reflection vs refraction
            float cosThetaI = abs(dot(-ray.dir, isect.normal));
            float reflectance = fresnelReflectance(cosThetaI, isect.material.ior);

            if (randomFloat() < reflectance) {
                // Reflection
                vec3 reflectDir = reflect(ray.dir, isect.normal);
                ray.org = isect.position + isect.normal * epsilon;
                ray.dir = normalize(reflectDir);
            } else {
                // Refraction
                float eta = 1.0 / isect.material.ior;
                if (!isect.frontfacing) {
                    eta = isect.material.ior;
                }
                vec3 refractDir = refract(ray.dir, isect.normal, eta);
                if (length(refractDir) < 0.001) {
                    // Total internal reflection, reflect instead
                    refractDir = reflect(ray.dir, isect.normal);
                    ray.org = isect.position + isect.normal * epsilon;
                } else {
                    ray.org = isect.position - isect.normal * epsilon;
                }
                ray.dir = normalize(refractDir);
            }
            ray.minT = epsilon;
            ray.maxT = 1e10;

            throughput *= isect.material.color;

        }
        // Mirror/Reflective materials
        else if (isect.material.reflectivity > 0.0) {
            // Reflective material
            vec3 reflectDir = reflect(ray.dir, isect.normal);

            ray.org = isect.position + isect.normal * epsilon;
            ray.dir = normalize(reflectDir);
            ray.minT = epsilon;
            ray.maxT = 1e10;

            throughput *= isect.material.color * isect.material.reflectivity;

        }
        // Diffuse bounce
        else {
            // Direct lighting
            vec3 lightSamplePos = randomPointOnRectangle(
                lightPos,
                lightTangent,
                lightBitangent,
                lightWidth,
                lightHeight
            );
            vec3 lightDir = lightSamplePos - isect.position;
            float lightDistance = length(lightDir);
            lightDir = normalize(lightDir);

            float diffuseLight = max(dot(isect.normal, lightDir), 0.0);

            // Shadow test
            Ray shadowRay;
            shadowRay.org = isect.position + isect.normal * epsilon;
            shadowRay.dir = lightDir;
            shadowRay.minT = epsilon;
            shadowRay.maxT = lightDistance - epsilon;

            Intersection shadowIsect = intersectScene(shadowRay);
            if (shadowIsect.hit && length(shadowIsect.material.emission) > 0.0) {
                // Hit the light source
                shadowIsect.hit = false;
            }
            if (shadowIsect.hit) {
                diffuseLight = 0.0;
            }

            float lightArea = lightWidth * lightHeight;
            float cosTheta = abs(dot(lightNormal, -lightDir));
            float geometricTerm = (cosTheta * lightArea) / max(lightDistance * lightDistance, 0.01);

            vec3 directColor = isect.material.color * diffuseLight * lightIntensity * geometricTerm;

            if (diffuseLight > 0.0 && isect.material.specularProbability > 0.0) {
                vec3 viewDir = normalize(-ray.dir);
                vec3 halfDir = normalize(lightDir + viewDir);
                float specAngle = max(dot(isect.normal, halfDir), 0.0);

                float shininess = mix(5.0, 200.0, isect.material.smoothness);
                float specular = pow(specAngle, shininess);

                directColor += vec3(1.0) * specular * isect.material.specularProbability * lightIntensity * geometricTerm;
            }

            color += throughput * directColor;

            // Decide between diffuse and specular bounce
            bool isSpecular = randomFloat() < isect.material.specularProbability;

            if (isSpecular) {
                // Specular reflection
                vec3 reflectDir = reflect(ray.dir, isect.normal);
                vec3 diffuseDir = randomOnHemisphere(isect.normal);

                // Mix between diffuse and specular based on smoothness
                vec3 finalDir = normalize(mix(diffuseDir, reflectDir, isect.material.smoothness));

                ray.org = isect.position + isect.normal * epsilon;
                ray.dir = finalDir;
                ray.minT = epsilon;
                ray.maxT = 1e10;

                throughput *= isect.material.color;
            } else {
                // Diffuse bounce
                ray.org = isect.position + isect.normal * epsilon;
                ray.dir = randomOnHemisphere(isect.normal);
                ray.minT = epsilon;
                ray.maxT = 1e10;

                throughput *= isect.material.color;
            }
        }

        // Russian roulette termination
        float p = max(max(throughput.r, throughput.g), throughput.b);
        if (randomFloat() > p) {
            break;
        }
        throughput /= p;
    }
    return color;
}

void main() {

    if (accumulationMode == 0) {
        // Display mode
        vec3 accumulated = texture(prevFrameTex, TexCoord).rgb;

        vec3 mapped = accumulated / (accumulated + vec3(1.0));
        mapped = pow(mapped, vec3(1.0 / 2.2)); // Gamma correction

        FragColor = vec4(mapped, 1.0);
    } else {
        // Accumulation mode
        // Initialize RNG
        rngState = uint(gl_FragCoord.x) + uint(gl_FragCoord.y) * uint(resolution.x) + uint(frameCount) * 73856093u;
        // Generate camera ray
        vec3 forward = normalize(cameraLookAt - cameraPos);
        vec3 right = normalize(cross(forward, cameraUp));
        vec3 up = cross(right, forward);

        float aspectRatio = resolution.x / resolution.y;
        float fovScale = tan(cameraFov * 0.5 * pi / 180.0);

        vec2 uv = (gl_FragCoord.xy / resolution) * 2.0 - 1.0;
        uv.x *= aspectRatio;
        uv *= fovScale;

        uv += (vec2(randomFloat(), randomFloat()) - 0.5) / resolution;

        Ray ray;
        ray.org = cameraPos;
        ray.dir = normalize(forward + uv.x * right + uv.y * up);
        ray.minT = 0.001;
        ray.maxT = 1e10;

        vec3 newSample = traceRay(ray, maxDepth);

        // Blend with previous samples
        vec3 prevAccumulated = texture(prevFrameTex, TexCoord).rgb;
        vec3 accumulated = prevAccumulated + (newSample - prevAccumulated) / float(accumulationSamples + 1);

        FragColor = vec4(accumulated, 1.0);
        //vec3 color = traceRay(ray, maxDepth);
    }
}