#version 330 core
out vec4 FragColor;

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;

#define MAX_LIGHTS 8

uniform sampler2D uTexture;
uniform int   uUseTexture;     // 1 = 用算法生成的纹理，0 = 用纯色 uBaseColor
uniform vec3  uBaseColor;
uniform vec3  uTint;           // 材质着色（略微偏黄或偏灰）
uniform float uEmissive;       // >0 表示自发光材质（灯管）

uniform vec3  uCameraPos;
uniform float uAmbient;

uniform int   uLightCount;
uniform vec3  uLightPos[MAX_LIGHTS];
uniform vec3  uLightColor[MAX_LIGHTS];
uniform float uLightIntensity[MAX_LIGHTS];

uniform vec3  uFogColor;
uniform float uFogDensity;
uniform vec2  uResolution;

// 轻微晕影，让画面中心更"闷"，边缘更暗
float vignette(vec2 uv)
{
    float d = length((uv - vec2(0.5)) * vec2(1.25, 1.0));
    return smoothstep(0.95, 0.35, d);
}

void main()
{
    vec3 albedo = uBaseColor;
    if (uUseTexture == 1)
        albedo = texture(uTexture, vUV).rgb;
    albedo *= uTint;

    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCameraPos - vWorldPos);

    // 环境项：均匀漫反射底色，让天花板与背光面也不至于死黑
    vec3 light = albedo * uAmbient * (0.85 + 0.15 * max(dot(N, vec3(0.0, 1.0, 0.0)), 0.0));

    // 点光源：与场景中荧光灯位置一一对应，按距离平方衰减
    for (int i = 0; i < uLightCount; ++i)
    {
        vec3  toLight = uLightPos[i] - vWorldPos;
        float dist    = length(toLight);
        vec3  L       = toLight / max(dist, 0.0001);
        float ndl     = max(dot(N, L), 0.0);

        // 射线在灯与点之间：反方向也要有微弱的包裹光，模拟灯管两侧的漫射
        float wrap = max(dot(N, -L), 0.0) * 0.15;

        float atten = 1.0 / (1.0 + 0.085 * dist + 0.035 * dist * dist);
        light += albedo * uLightColor[i] * uLightIntensity[i] * (ndl + wrap) * atten;

        // 极弱的全向补光：模拟封闭走廊里灯光的多次反射，让天花板、背光面不至于死黑
        light += albedo * uLightColor[i] * uLightIntensity[i] * 0.10 * atten;
    }

    vec3 color = light;

    // 自发光材质直接叠加
    color += albedo * uEmissive;

    // 指数雾：远处走廊被雾吃掉，形成"看不到尽头"的纵深感
    float dist  = length(uCameraPos - vWorldPos);
    float fog   = 1.0 - exp(-uFogDensity * dist);
    color = mix(color, uFogColor, clamp(fog, 0.0, 1.0));

    color *= vignette(gl_FragCoord.xy / uResolution);

    // 柔和的高光压缩，避免灯下的墙纸被压成一片死白
    color = vec3(1.0) - exp(-color * 1.35);

    FragColor = vec4(color, 1.0);
}
