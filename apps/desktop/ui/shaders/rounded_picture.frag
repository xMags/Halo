#version 440
// A picture in a rounded frame, drawn straight from its own texture. The
// usual way, a layer masked by a rounded rectangle, draws the picture into
// an offscreen texture first and then samples that texture again where Qt
// places it; at a fractional screen scale it lands a fraction of a pixel off
// and every pixel is blended with its neighbour, which reads as blur. Here
// the picture is sampled once, so when it is exactly the frame's pixels and
// sampled at the nearest pixel it reaches the screen unchanged.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // The frame, in logical pixels.
    vec2 frame;
    // Its corner radius, in logical pixels.
    float radius;
    // Device pixels per logical pixel: the width of the corners' soft edge.
    float pixelRatio;
    // The part of the picture shown, in texture coordinates (x, y, w, h):
    // the whole picture when it is the frame's own pixels.
    vec4 crop;
    // The picture's scale inside the frame (a hover zoom), about its centre.
    float zoom;
    // Device pixels inside the frame over which its edge fades out: 0 for a
    // frame on whole pixels, whose sides are the quad's own; 1 for a tilted
    // one, whose quad sides would otherwise cut through pixels and step.
    float edge;
};

layout(binding = 1) uniform sampler2D source;

void main() {
    // Distance outside the rounded rectangle (negative inside), in logical
    // pixels, turned into coverage over one device pixel.
    vec2 p = qt_TexCoord0 * frame;
    vec2 q = abs(p - frame * 0.5) - (frame * 0.5 - vec2(radius));
    float outside = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
    float coverage = clamp(0.5 - outside * pixelRatio - edge, 0.0, 1.0);

    vec2 t = (qt_TexCoord0 - 0.5) / zoom + 0.5;
    vec2 uv = crop.xy + t * crop.zw;
    fragColor = texture(source, uv) * coverage * qt_Opacity;
}
