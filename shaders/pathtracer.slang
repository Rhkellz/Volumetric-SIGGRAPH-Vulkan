
[[vk::binding(0, 0)]] RWTexture2D<float4> image;

[shader("compute")]
[numthreads(16, 16, 1)]
void main(uint3 dispatchThreadID : SV_DispatchThreadID) {
    int2 pixelCoord = int2(dispatchThreadID.xy);

    uint2 imageDim;
    image.GetDimensions(imageDim.x, imageDim.y);

    if (pixelCoord.x < imageDim.x && pixelCoord.y < imageDim.y) {
        float4 curr = image[pixelCoord];
        image[pixelCoord] = float4(0.01, 0.0, 0.0, 1.0) + curr;
    }
}