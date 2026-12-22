// RR2 project: what a vendor's temporal resolve needs to be told about its history (disocclusion_pass.h): a pixel of the world that something nearer covered in the last picture has no history of its own. Such a pixel gets 1 in
// the reactive mask (an additive blend). The second target keeps the frame's depth for the next one.
#include "rhi/shaders/rhi_heap.hlsli"
#include "render/post/post_layout.h"

cbuffer Root : register(b0) {
    uint gHeapBase;
    uint gWidth;
    uint gHeight;
    uint gHistoryRead;      // which depth texture holds the last frame's; 2: neither does, nothing is marked
    float4 gJitters;        // this frame's (x, y) and the last one's (z, w), in pixels: a surface that would sit at P unjittered was drawn at P + jitter
    float4 gToLast0;        // unjittered clip space now to the last frame's (row matrices), for what does not move in the world
    float4 gToLast1;
    float4 gToLast2;
    float4 gToLast3;
};

struct Out {
    float reactive : SV_Target0;
    float depth : SV_Target1;
};

Out main_ps(float4 position : SV_Position)
{
    Texture2D<float> depth = KAMATA_HEAP(Tex2DFloat, gHeapBase + DISOCCLUSION_SLOT_DEPTH);
    Texture2D<float2> motion = KAMATA_HEAP(Tex2DFloat2, gHeapBase + DISOCCLUSION_SLOT_MOTION);
    const int2 pixel = int2(position.xy);
    Out o;
    o.depth = depth.Load(int3(pixel, 0));
    o.reactive = 0.0;
    if (gHistoryRead > 1)
        return o;
    const float2 size = float2(gWidth, gHeight);
    const float2 now = position.xy - gJitters.xy;
    const float2 ndc = float2(now.x / size.x * 2.0 - 1.0, 1.0 - now.y / size.y * 2.0);
    const float4 clip = ndc.x * gToLast0 + ndc.y * gToLast1 + o.depth * gToLast2 + gToLast3;
    if (clip.w <= 0.0)
        return o;
    const float3 last = clip.xyz / clip.w;
    const float2 at = float2(last.x * 0.5 + 0.5, 0.5 - last.y * 0.5) * size;
    // A thing with a motion of its own (a car, a wheel) was not where the camera's motion alone would have it: the depth it had is not known here, and the resolve is left to judge.
    const float2 moved = motion.Load(int3(pixel, 0)) * size - (at - now);
    if (dot(moved, moved) > DISOCCLUSION_STILL_PIXELS * DISOCCLUSION_STILL_PIXELS)
        return o;
    // The four samples round the place it had. All nearer than it was: it was covered. (One of the four is not nearer on a surface seen at a slant and at the edge of what stands before it.)
    const int2 corner = int2(floor(at + gJitters.zw - 0.5));
    if (any(corner < 0) || any(corner + 1 >= int2(size)))
        return o;
    Texture2D<float> before = KAMATA_HEAP(Tex2DFloat, gHeapBase + DISOCCLUSION_SLOT_HISTORY + gHistoryRead);
    const float farthest = min(min(before.Load(int3(corner, 0)), before.Load(int3(corner + int2(1, 0), 0))), min(before.Load(int3(corner + int2(0, 1), 0)), before.Load(int3(corner + 1, 0))));
    o.reactive = farthest > max(last.z, 0.0) * DISOCCLUSION_NEARER + 1e-7 ? 1.0 : 0.0;   // (reversed depth: the nearer is the larger, and it goes by 1 / distance)
    return o;
}
