// The normal of the surface a pixel shows, from the world positions of the pixel and its four neighbours (the full-screen ray-tracing passes have no normal target): p, the left and the right one, the upper and the lower one.
// On an axis whose three pixels lie on one plane (their relative second difference is within `tolerance`: independent of the resolution, the distance and the slant) the central difference; where they do not (a silhouette, a
// crease, a thin object) the step to the nearer neighbour alone, which is on the pixel's own surface: leaving such a pixel without its light or its shadow draws a line around every object.
// Not of unit length; zero where the three points give none.
float3 rtAxisStep(float3 before, float3 after, float tolerance)
{
    const float a = length(before), b = length(after);
    if (length(after - before) <= tolerance * max(a, b))
        return before + after;
    return a < b ? before : after;
}

float3 rtDepthNormal(float3 p, float3 left, float3 right, float3 up, float3 down, float tolerance)
{
    return cross(rtAxisStep(p - left, right - p, tolerance), rtAxisStep(p - up, down - p, tolerance));
}
