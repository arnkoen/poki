@cs generate_mip
//src_mip is bound as a readwrite storage image rather than a texture on purpose: an
//image can't be bound as a texture and a storage image in the same sg_apply_bindings()
//call, but two storage image views of the same image are fine. That's what lets us
//generate the whole chain in place instead of ping-ponging between two images.
layout(binding=0, rgba8) uniform image2D src_mip;
layout(binding=1, rgba8) uniform writeonly image2D dst_mip;

layout(local_size_x=8, local_size_y=8, local_size_z=1) in;

void main() {
    ivec2 dst_coord = ivec2(gl_GlobalInvocationID.xy);
    ivec2 dst_size = imageSize(dst_mip);

    if (dst_coord.x >= dst_size.x || dst_coord.y >= dst_size.y) {
        return;
    }

    //2x2 box filter. The min() clamps keep the taps in bounds when the source level
    //has odd dimensions (in that case the last row/column is dropped, same as the
    //cpu path in cro_mipmap.h).
    ivec2 src_size = imageSize(src_mip);
    ivec2 s0 = min(dst_coord * 2, src_size - 1);
    ivec2 s1 = min(s0 + 1, src_size - 1);

    vec4 color = 0.25 * (imageLoad(src_mip, ivec2(s0.x, s0.y))
                       + imageLoad(src_mip, ivec2(s1.x, s0.y))
                       + imageLoad(src_mip, ivec2(s0.x, s1.y))
                       + imageLoad(src_mip, ivec2(s1.x, s1.y)));

    imageStore(dst_mip, dst_coord, color);
}

@end

@program generate_mip generate_mip
