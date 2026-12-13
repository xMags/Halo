#version 440
// The window's last pass while it shows HDR10: the video (PQ, BT.2020, from
// mpv) and the rest of the scene (sRGB, premultiplied) are blended in linear
// light, so translucent controls over the video look as they do in SDR, then
// encoded to PQ once. SDR content goes to Windows' SDR white level, so the app
// looks like any other SDR window on an HDR desktop.
//
// With `hdr` at 0 (an SDR window) it draws the scene over the video as plain
// SDR, which is what the scene would look like without this pass.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // Windows' SDR white level, in nits.
    float sdrWhite;
    // 1 for an HDR10 window, 0 for SDR.
    float hdr;
    // Where the video lies in the window, in 0..1 window coordinates:
    // x, y, width, height.
    vec4 videoRect;
};

layout(binding = 1) uniform sampler2D source;
layout(binding = 2) uniform sampler2D video;

const float m1 = 0.1593017578125;
const float m2 = 78.84375;
const float c1 = 0.8359375;
const float c2 = 18.8515625;
const float c3 = 18.6875;

// PQ signal to light, as a fraction of 10000 nits.
vec3 pqToLinear(vec3 e) {
    vec3 p = pow(clamp(e, 0.0, 1.0), vec3(1.0 / m2));
    return pow(max(p - c1, 0.0) / (c2 - c3 * p), vec3(1.0 / m1));
}

vec3 linearToPq(vec3 l) {
    vec3 p = pow(clamp(l, 0.0, 1.0), vec3(m1));
    return pow((c1 + c2 * p) / (1.0 + c3 * p), vec3(m2));
}

vec3 srgbToLinear(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
}

void main() {
    vec4 scene = texture(source, qt_TexCoord0);
    vec2 inVideo = (qt_TexCoord0 - videoRect.xy) / videoRect.zw;
    bool covered = videoRect.z > 0.0 && videoRect.w > 0.0 && all(greaterThanEqual(inVideo, vec2(0.0)))
                   && all(lessThanEqual(inVideo, vec2(1.0)));
    vec3 picture = covered ? texture(video, inVideo).rgb : vec3(0.0);

    if (hdr < 0.5) {
        fragColor = vec4(picture * (1.0 - scene.a) + scene.rgb, 1.0) * qt_Opacity;
        return;
    }

    // Columns: one unit of BT.709 red, green and blue, in BT.2020.
    const mat3 to2020 = mat3(0.6274, 0.0691, 0.0164,
                             0.3293, 0.9195, 0.0880,
                             0.0433, 0.0114, 0.8956);
    vec3 videoLight = pqToLinear(picture);
    vec3 sceneLight = scene.a > 0.0 ? to2020 * srgbToLinear(scene.rgb / scene.a) * (sdrWhite / 10000.0)
                                    : vec3(0.0);
    vec3 light = videoLight * (1.0 - scene.a) + sceneLight * scene.a;
    fragColor = vec4(linearToPq(light), 1.0) * qt_Opacity;
}
