#version 440
// A backdrop drawn in one pass from its pictures' own textures: up to two
// pictures crossfading over a base colour, a scrim over them, all inside a
// rounded frame that fades out toward its bottom. The usual way, a layer of
// all that masked by a gradient, samples the layer a second time where Qt
// places it; at a fractional screen scale that lands between pixels and
// blurs the picture (see rounded_picture.frag). Each picture here should be
// the frame's own pixels (`image://art`), so with nearest sampling at rest it
// reaches the screen unchanged.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // The frame, in logical pixels.
    vec2 frame;
    // Its corner radius, in logical pixels (0 for square corners).
    float radius;
    // Device pixels per logical pixel: the width of the corners' soft edge.
    float pixelRatio;
    // Where, as a share of the height, the fade to transparent starts; it is
    // gone at the bottom. 1 for no fade.
    float fadeFrom;
    // Under the pictures (premultiplied, as Qt passes colours).
    vec4 base;
    // Each picture's opacity; the second is drawn over the first.
    float opacityA;
    float opacityB;
    // The pictures' scale inside the frame, about its centre.
    float zoom;
};

layout(binding = 1) uniform sampler2D pictureA;
layout(binding = 2) uniform sampler2D pictureB;
// The scrim, the frame's size; a smooth gradient, so sampling it between
// pixels costs nothing.
layout(binding = 3) uniform sampler2D scrim;

vec4 over(vec4 top, vec4 under) {
    return top + under * (1.0 - top.a);
}

void main() {
    vec2 p = qt_TexCoord0 * frame;
    vec2 q = abs(p - frame * 0.5) - (frame * 0.5 - vec2(radius));
    float outside = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
    float coverage = clamp(0.5 - outside * pixelRatio, 0.0, 1.0);
    float fade = fadeFrom >= 1.0 ? 1.0 : clamp((1.0 - qt_TexCoord0.y) / (1.0 - fadeFrom), 0.0, 1.0);

    vec2 t = (qt_TexCoord0 - 0.5) / zoom + 0.5;
    vec4 colour = base;
    colour = over(texture(pictureA, t) * opacityA, colour);
    colour = over(texture(pictureB, t) * opacityB, colour);
    colour = over(texture(scrim, qt_TexCoord0), colour);
    fragColor = colour * (coverage * fade * qt_Opacity);
}
