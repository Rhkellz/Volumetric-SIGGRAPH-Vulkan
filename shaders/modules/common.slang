module common;

public struct PreviewPushConstants {
    public float3 SUN_DIR;
    public uint frame;
}

public struct SnapshotPushConstants {
    public float3 SUN_DIR;
    public uint frame;
    public uint curr_sample;
}

public struct CameraData {
    public float3 camera_pos;
    public float3 camera_forward;
    public float3 camera_up;
    public float3 camera_right;
    public float FOV;
}

public static const float PI = float.getPi();

public static const float EXPOSURE = 2.3;

// Sun Parameters
public static const float3 SUN_COLOR = float3(1.0, 1.0, 1.0);
public static const float3 SUN_INTENSITY = float3(12.0); // irradiance
public static const float SUN_ANGULAR_RADIUS = 0.01465;  // angular radius of the diska
public static const float SUN_SOLID_ANGLE = 2.0 * PI * (1.0 - cos(SUN_ANGULAR_RADIUS));
public static const float3 SUN_RADIANCE = SUN_INTENSITY / SUN_SOLID_ANGLE; // radiance seen by camera
public static const float SUN_DARKENING_MULT = 3.0;                        // cosmetic enhancement, can scale up

// World Parameters
public static const float PLANET_RADIUS = 6375.0;
public static const float ATMOSPHERE_RADIUS = 6560.0;
public static const float3 PLANET_CENTER = float3(0.0, -(PLANET_RADIUS + 0.1), 0.0);

// Cloud Parameters
public static const float HG_G = 0.90;
public static const float MU_S = 15.0;
public static const float MU_A = 1.001; // .001 is closer to a real cloud
public static const float3 CLOUD_CENTER = float3(0.0, 3.0, -10.0);
public static const float CLOUD_RADIUS = 2.5;

// Atmosphere Parameters (km-1)
public static const float3 BETA_RAYLEIGH = float3(5.8e-3, 1.35e-2, 3.31e-2);
public static const float RAYLEIGH_SCALE_HEIGHT = 8.0;
public static const float3 BETA_MIE = float3(4.0e-3, 4.0e-3, 4.0e-3);
public static const float MIE_SCALE_HEIGHT = 1.2;
public static const float MIE_G = 0.758;
public static const float MIE_EXTINCTION_SCALE = 1.11;
public static const float3 OZONE_ABSORPTION = float3(0.4719e-3, 1.3656e-3, 0.0617e-3);
public static const float OZONE_CENTER = 25.0;
public static const float OZONE_SCALE_HEIGHT = 5.0;
public static const float OZONE_HALF_WIDTH = 15.0; // for realtime

// Ground Parameters
public static const float3 GROUND_ALBEDO = float3(0.20, 0.18, 0.15);


// RNG stuff
uint pcg_hash(uint v) {
    uint state = v * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

public uint rng_seed(uint2 px, uint2 imageDim, uint frameNum) {
    uint idx = px.y * uint(imageDim.x) + px.x;
    return pcg_hash(idx ^ pcg_hash(frameNum));
}

public struct Random {
    public uint state = 0;

    [mutating]
    public float rand() {
        state = pcg_hash(state);
        return float(state >> 8u) * (1.0 / 16777216.0);
    }
}

// SDF stuff

float sdfSphere(float3 p, float3 center, float rad) {
    return length(center - p) - rad;
}

public float map(float3 p) {
    return sdfSphere(p, CLOUD_CENTER, CLOUD_RADIUS / 1.3);
}

public float3 generateRay(float2 fragCoord, uint2 imageDim, CameraData camData) {
    float2 uv = (fragCoord * 2.0 - imageDim.xy) / imageDim.y;
    float tan_half_fov = tan(PI / 360.0 * camData.FOV);
    return normalize(camData.camera_forward + uv.x * tan_half_fov * camData.camera_right
                                - uv.y * tan_half_fov * camData.camera_up);
}

public bool intersectSphere(float3 ro, float3 rd, float3 center, float R, out float t0, out float t1) {
    float3 oc = ro - center;
    float b = dot(rd, oc);
    float d = length(oc);
    float h = d - R;
    float c = h * (d + R);
    float disc = b * b - c;
    if (disc < 0.0) return false;
    float s = sqrt(disc);
    float t1p = -b + s;
    if (t1p < 0.0) return false;
    float t0p = (abs(t1p) > 1e-6) ? (c / t1p) : (-b - s);
    t0 = t0p;
    t1 = t1p;
    return true;
}

public bool intersectScene(float3 ro, float3 rd,
                    out float t_atmo0, out float t_atmo1,
                    out float t_ground0, out float t_ground1,
                    out bool hit_ground)
{

    bool hit_atmo = intersectSphere(ro, rd, PLANET_CENTER,
                                   ATMOSPHERE_RADIUS, t_atmo0, t_atmo1);
    hit_ground = hit_atmo &&
                intersectSphere(ro, rd, PLANET_CENTER,
                                PLANET_RADIUS, t_ground0, t_ground1);
    return hit_atmo;
}

// analytic entry/exit interval of the cloud volume
public bool cloudInterval(float3 ro, float3 rd, out float t0, out float t1) {
    if (!intersectSphere(ro, rd, CLOUD_CENTER, CLOUD_RADIUS, t0, t1)) return false;
    t0 = max(t0, 0.0);
    return t1 > t0;
}

void basis(float3 n, out float3 t, out float3 b) { // AI generated
    float s = n.z >= 0.0 ? 1.0 : -1.0;
    float a = -1.0 / (s + n.z);
    float c = n.x * n.y * a;
    t = float3(1.0 + s * n.x * n.x * a, s * c, -s * n.x);
    b = float3(c, s + n.y * n.y * a, -n.y);
}

// == phase functions ==
public float phaseHG(float g, float cos_t) {
    cos_t = clamp(cos_t, -1.0, 1.0);
    float denom = max(1.0 + g * g - 2.0 * g * cos_t, 1e-6);
    return (1.0 - g * g) / (4.0 * PI * denom * sqrt(denom));
}

public float phaseRayleigh(float c) {
    return (3.0 / (16.0 * PI)) * (1.0 + c * c);
}

public float phaseMie(float g, float c) {
    float g2 = g * g;
    float denom = max(1.0 + g2 - 2.0 * g * c, 1e-4);
    return (3.0 / (8.0 * PI)) * ((1.0 - g2) * (1.0 + c * c))
         / ((2.0 + g2) * denom * sqrt(denom));
}

public float3 sample_HG_phase(float3 dir, float g, inout Random rng) { // AI generated, this is inversion sampling
    float u1 = rng.rand();
    float u2 = rng.rand();

    float cos_theta;
    if (abs(g) < 1e-3) {
        cos_theta = 1.0 - 2.0 * u1;
    } else {
        float sq = (1.0 - g * g) / (1.0 - g + 2.0 * g * u1);
        cos_theta = (1.0 + g * g - sq * sq) / (2.0 * g);
    }

    float sin_theta = sqrt(max(0.0, 1.0 - cos_theta * cos_theta));
    float phi = 6.2831853 * u2;

    float3 t, b;
    basis(dir, t, b);
    return sin_theta * cos(phi) * t + sin_theta * sin(phi) * b + cos_theta * dir;
}