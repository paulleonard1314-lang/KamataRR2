// Whether a ray may be traced: its origin, its direction and its length are finite. DXR leaves a ray with a NaN or an infinity undefined, and hardware may never come back from one (the device is lost as hung). Such a ray
// comes from a degenerate surface: a zero normal of a model, a neighbour pixel at infinity.
#ifndef KAMATA_RT_FINITE_HLSLI
#define KAMATA_RT_FINITE_HLSLI

bool rtFinite(float3 origin, float3 direction, float length_)
{
    return isfinite(dot(origin, float3(1.0, 1.0, 1.0)) + dot(direction, float3(1.0, 1.0, 1.0)) + length_);
}

#endif
