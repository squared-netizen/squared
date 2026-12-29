// The sprite batch's shaders for the vulkan backend: one quad per sprite,
// its texture times its colour, straight alpha (as gles/sprite_batch.cpp's
// GLSL). squared's build (build/squared.lua) compiles this file twice with
// clang, which turns HLSL into SPIR-V:
//
//   -D SQ_VERTEX -T vs_6_6 -E vertex_main   sprite.vs.spv
//   -D SQ_PIXEL  -T ps_6_6 -E pixel_main    sprite.ps.spv
//
// One stage a compile: clang 23 crashes on a file whose other entry point
// it is not compiling (docs/design/research/vulkan-drawing.md).

// The camera's matrix, column-major as sq::math::Matrix4 stores it.
struct Projection
{
    float4x4 combined;
};

[[vk::push_constant]] Projection projection;

[[vk::binding( 0, 0 )]] Texture2D<float4> sprite_texture;
[[vk::binding( 1, 0 )]] SamplerState sprite_sampler;

// One vertex: a SpriteVertex (sprite_batch.cppm); its colour is a byte a
// channel in the buffer, 0 to 1 here.
struct VertexIn
{
    [[vk::location( 0 )]] float2 position : POSITION;
    [[vk::location( 1 )]] float2 texel : TEXCOORD0;
    [[vk::location( 2 )]] float4 color : COLOR0;
};

struct VertexOut
{
    float4 position : SV_Position;
    [[vk::location( 0 )]] float2 texel : TEXCOORD0;
    [[vk::location( 1 )]] float4 color : COLOR0;
};

#if defined( SQ_VERTEX )

VertexOut vertex_main( VertexIn input )
{
    VertexOut output;
    output.position =
        mul( projection.combined, float4( input.position, 0.0, 1.0 ) );
    output.texel = input.texel;
    output.color = input.color;
    return output;
}

#else

float4 pixel_main( VertexOut input ) : SV_Target
{
    return sprite_texture.Sample( sprite_sampler, input.texel ) *
           input.color;
}

#endif
