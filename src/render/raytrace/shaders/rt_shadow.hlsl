// K9 RT2: the ray-traced sun shadow (docs/status/k9/rt2.md). A full-screen pass after the opaque scene: the world position of each pixel from the depth, one ray towards the sun (the game's own light, the frame's
// `RayTracingFrame::sun`), the closest hit decides: a pixel is darkened only when that first hit is a car, a prop or a scenery object (instance kinds 1 to 3). The course blocks the ray (it is the closest hit, so a car
// on a bridge casts nothing on the road below) but never darkens itself (its light is baked in its vertex colours). What of the course lies beyond the car does not matter: rt_shadows.h. Hard shadow, no denoiser. The darkening is a multiply blend of the pass's pipeline; where it darkens, the reactive mask is
// raised (an additive blend of target 1, saturating) so that the temporal resolve does not smear a shadow that moves.
//
// The surface's normal comes from the depth around the pixel (there is no normal target: rt_depth_normal.hlsli).
#include "rhi/shaders/rhi_heap.hlsli"
#include "rt_layout.h"
#include "render/raytrace/shaders/rt_depth_normal.hlsli"
#include "render/raytrace/shaders/rt_finite.hlsli"

cbuffer Root : register(b0)
{
    uint heapBase;      // the ray-tracing set (TLAS)
    uint depthIndex;    // the scene's depth as a texture (heap index)
    uint width;
    uint height;
    float4 inverse0;    // the inverse of the unjittered view-projection (row matrices)
    float4 inverse1;
    float4 inverse2;
    float4 inverse3;
    float4 sun;         // xyz: towards the sun, in the world; w: the factor a shadowed pixel keeps (the game's volume is black at alpha 0x40 of 0x80: 0.5)
    float4 cameraAndBias; // xyz: the camera; w: the ray's start offset in world units per unit of distance
    float4 limits;      // x: the ray's length, y: the offset along the normal (world units, at distance 0), z: the planarity tolerance (the relative difference of the steps to the two neighbours of an axis)
};

float4 worldPoint(float2 ndc, float depth)
{
    const float4 p = ndc.x * inverse0 + ndc.y * inverse1 + depth * inverse2 + inverse3;
    return p / p.w;
}

float4 main_vs(uint id : SV_VertexID) : SV_Position
{
    const float2 corner = float2((id << 1) & 2, id & 2);
    return float4(corner * 2.0 - 1.0, 0.0, 1.0);
}

float3 worldAt(Texture2D<float> depth, int2 pixel, out float d)
{
    d = depth.Load(int3(clamp(pixel, int2(0, 0), int2(width - 1, height - 1)), 0));
    const float2 ndc = float2((float(pixel.x) + 0.5) / float(width) * 2.0 - 1.0, 1.0 - (float(pixel.y) + 0.5) / float(height) * 2.0);
    return worldPoint(ndc, d).xyz;
}

struct Out
{
    float4 colour : SV_Target0;     // multiplied into the scene's colour
    float reactive : SV_Target1;    // added to the reactive mask
};

Out untouched()
{
    Out o;
    o.colour = float4(1, 1, 1, 1);
    o.reactive = 0.0;
    return o;
}

Out main_ps(float4 position : SV_Position)
{
    Texture2D<float> depth = KAMATA_HEAP(Tex2DFloat, depthIndex);
    RaytracingAccelerationStructure tlas = KAMATA_HEAP(Tlas, heapBase + RT_SLOT_TLAS);
    const int2 pixel = int2(position.xy);
    float d0, dx0, dx1, dy0, dy1;
    const float3 p = worldAt(depth, pixel, d0);
    if (d0 <= 0.0)
        return untouched();   // the sky (reversed depth: 0 is the far plane)
    if (pixel.x < 1 || pixel.y < 1 || pixel.x >= int(width) - 1 || pixel.y >= int(height) - 1)
        return untouched();   // the picture's border: no neighbour on one side
    const float3 px0 = worldAt(depth, pixel + int2(-1, 0), dx0), px1 = worldAt(depth, pixel + int2(1, 0), dx1);
    const float3 py0 = worldAt(depth, pixel + int2(0, -1), dy0), py1 = worldAt(depth, pixel + int2(0, 1), dy1);
    const float3 toCamera = cameraAndBias.xyz - p;
    const float distanceToCamera = length(toCamera);
    float3 n = rtDepthNormal(p, px0, px1, py0, py1, limits.z);
    const float nLength = length(n);
    if (nLength < 1e-12 || !isfinite(nLength))
        return untouched();
    n /= nLength;
    if (dot(n, toCamera) < 0.0)
        n = -n;
    const float3 toSun = normalize(sun.xyz);
    if (dot(n, toSun) <= 0.02)
        return untouched();   // a surface turned away from the sun is not lit by it: nothing to darken (and a ray from it would hit its own body)

    RayDesc ray;
    ray.Origin = p + n * (limits.y + distanceToCamera * cameraAndBias.w) + toSun * (limits.y * 0.5);
    ray.Direction = toSun;
    ray.TMin = 0.0;
    ray.TMax = limits.x;
    if (!rtFinite(ray.Origin, ray.Direction, ray.TMax))
        return untouched();
    RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
    q.TraceRayInline(tlas, 0, 0xFF, ray);
    while (q.Proceed())
    {
        if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
            q.CommitNonOpaqueTriangleHit(); // (alpha-tested geometry counts as solid)
    }
    Out o = untouched();
    if (q.CommittedStatus() == COMMITTED_TRIANGLE_HIT)
    {
        StructuredBuffer<uint4> info = KAMATA_HEAP(StructUint4, heapBase + RT_SLOT_INFO);
        const uint kind = info[q.CommittedInstanceIndex()].x;   // RtKind: course 0, car 1, prop 2, scenery 3
        if (kind != 0u)
        {
            // A prop or a scenery object in the course's shade casts none: they stand still, and the shade is in the bake. A second ray against the course alone (instance mask 1).
            bool shaded = false;
            if (kind != 1u)
            {
                RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_FORCE_OPAQUE> c;
                c.TraceRayInline(tlas, 0, 0x1, ray);
                while (c.Proceed())
                {
                    if (c.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
                        c.CommitNonOpaqueTriangleHit();
                }
                shaded = c.CommittedStatus() == COMMITTED_TRIANGLE_HIT;
            }
            if (!shaded)
            {
                float kept = sun.w;
                if (kind == 1u)
                {
                    // Under a roof (a tunnel, a bridge) there is no sun to cast a car's outline: only the dark close under the car stays. A ray straight up against the course, for the pixels a car darkens.
                    RayDesc up = ray;
                    up.Direction = float3(0.0, -1.0, 0.0);   // (the world's y is down)
                    up.TMax = RT_SHADOW_ROOF;
                    RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_FORCE_OPAQUE> r;
                    r.TraceRayInline(tlas, 0, 0x1, up);
                    while (r.Proceed())
                    {
                        if (r.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
                            r.CommitNonOpaqueTriangleHit();
                    }
                    if (r.CommittedStatus() == COMMITTED_TRIANGLE_HIT)
                        kept = lerp(sun.w, 1.0, saturate(q.CommittedRayT() / RT_SHADOW_UNDER_ROOF));
                }
                o.colour = float4(kept, kept, kept, 1.0);
                // Only a car's shadow moves against the road: the reactive mask is raised there (a prop's or a scenery object's shadow stays where the road is and the temporal resolve keeps it, edges smoothed).
                o.reactive = kind == 1u ? 1.0 : 0.0;
            }
        }
    }
    return o;
}
