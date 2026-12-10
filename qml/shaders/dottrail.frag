#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 outputSize;
    float dotSize;
    vec4 dotColor;
    vec2 point0;
    vec2 point1;
    vec2 point2;
    vec2 point3;
    vec2 point4;
    vec2 point5;
    vec2 point6;
};

float segmentDistance(vec2 pixel, vec2 start, vec2 end)
{
    vec2 segment = end - start;
    float lengthSquared = dot(segment, segment);
    float amount = lengthSquared > 0.001
        ? clamp(dot(pixel - start, segment) / lengthSquared, 0.0, 1.0)
        : 0.0;
    return length(pixel - (start + amount * segment));
}

// Tangent of the curve through the samples, not longer than the section it is used for: the
// newest section may be much shorter than the others and the curve would overshoot.
vec2 tangent(vec2 before, vec2 after, float limit)
{
    vec2 direction = (after - before) * 0.5;
    float size = length(direction);
    return size > limit ? direction * (limit / size) : direction;
}

// One section of the curve through the samples (Catmull-Rom spline), drawn as short straight
// pieces. The opacity fades along it.
float trailSection(vec2 pixel, vec2 before, vec2 start, vec2 end, vec2 after,
                   float startOpacity, float endOpacity)
{
    const int pieces = 8;
    float radius = max(1.0, dotSize * 0.42);
    float limit = length(end - start);
    vec2 startTangent = tangent(before, end, limit);
    vec2 endTangent = tangent(start, after, limit);
    float alpha = 0.0;
    vec2 previous = start;
    for (int i = 1; i <= pieces; ++i) {
        float t = float(i) / float(pieces);
        float t2 = t * t;
        float t3 = t2 * t;
        vec2 point = (2.0 * t3 - 3.0 * t2 + 1.0) * start + (t3 - 2.0 * t2 + t) * startTangent
                   + (-2.0 * t3 + 3.0 * t2) * end + (t3 - t2) * endTangent;
        float coverage = 1.0 - smoothstep(radius * 0.25, radius,
                                          segmentDistance(pixel, previous, point));
        float opacity = mix(startOpacity, endOpacity, (float(i) - 0.5) / float(pieces));
        alpha = max(alpha, coverage * opacity);
        previous = point;
    }
    return alpha;
}

void main()
{
    vec2 pixel = qt_TexCoord0 * outputSize;
    float alpha = 0.0;
    alpha = max(alpha, trailSection(pixel, point0, point0, point1, point2, 0.64, 0.52));
    alpha = max(alpha, trailSection(pixel, point0, point1, point2, point3, 0.52, 0.40));
    alpha = max(alpha, trailSection(pixel, point1, point2, point3, point4, 0.40, 0.29));
    alpha = max(alpha, trailSection(pixel, point2, point3, point4, point5, 0.29, 0.19));
    alpha = max(alpha, trailSection(pixel, point3, point4, point5, point6, 0.19, 0.11));
    alpha = max(alpha, trailSection(pixel, point4, point5, point6, point6, 0.11, 0.05));
    alpha *= dotColor.a;

    fragColor = vec4(dotColor.rgb * alpha, alpha) * qt_Opacity;
}
