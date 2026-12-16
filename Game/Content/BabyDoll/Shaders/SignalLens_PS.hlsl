// 신호탑 렌즈: 반투명 플라스틱 겉면 + 플라스틱 너머로 흐릿하게 비치는 가짜 내부.
// 렌즈는 물체 로컬 Y축을 축으로 하는 원통이라고 보고, 눈에서 표면으로 들어온 시선을 굴절시켜
// 안쪽의 전구(축 둘레의 빛나는 심지), 그 주변 번짐, 뒤쪽 반사판 골을 계산해 이미션으로 낸다.
// 렌즈 색은 재질 baseColor(obj_Col), 겉면 무늬는 baseColorTexture(g_Tex[0]), 밝기 배율은 g_Tex[3](emissiveTexture) 평균 * obj_Emission.
#include "common/registers_draw.hlsli"
#include "common/lighting.hlsli"

struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 tangent : TEXCOORD2;
    float3 worldPos : TEXCOORD3;
};

static const float LensIor      = 1.47f;
static const float LensRibs     = 40.0f;   // 렌즈 겉면 세로 골 수
static const float ReflectorRibs = 18.0f;  // 뒤쪽 반사판 골 수
static const float CoreRadius   = 0.20f;   // 전구 반지름 (렌즈 반지름 비)
static const float HaloRadius   = 0.38f;   // 전구 번짐 반지름 (렌즈 반지름 비)
static const float BulbHalfHeight = 0.20f; // 전구 세로 반높이 (렌즈 높이 비)
static const float LensHeight   = 1.39f;   // 렌즈 옆면 높이 / 반지름
static const float GlowStrength = 0.55f;   // 이전 꽉 찬 발광(0.5)과 비슷한 평균 밝기
static const float PlasticDiffusion = 0.7f; // 0 = 유리처럼 맑게 비침, 1 = 우윳빛 플라스틱처럼 빛이 다 퍼짐
static const float PlasticRough = 0.45f;  // 겉면 거칠기 (반사가 뭉개지는 정도)
static const float RibDepth     = 0.06f;  // 겉면 골 깊이 (0 = 매끈)

struct LensSurface
{
    float3 albedo;
    float3 normal;
    float  rough;
    float3 emission;
};

LensSurface EvaluateLens(PSInput input)
{
    const float3 axisOrigin = obj_W[3].xyz;
    const float3 axisDir = normalize(obj_W[1].xyz);

    const float3 P = input.worldPos;
    const float3 toP = P - axisOrigin;
    const float3 radial = toP - dot(toP, axisDir) * axisDir;
    const float lensRadius = max(length(radial), 1e-3f);
    const float3 outward = radial / lensRadius;
    const float3 around = cross(axisDir, outward);

    // 축 둘레 각도 (골 무늬용)
    float3 refAxis = abs(axisDir.y) < 0.9f ? float3(0, 1, 0) : float3(1, 0, 0);
    const float3 b1 = normalize(cross(axisDir, refAxis));
    const float3 b2 = cross(axisDir, b1);
    const float theta = atan2(dot(radial, b2), dot(radial, b1));

    // 겉면 세로 골: 노멀을 둘레 방향으로 흔든다
    float3 N = normalize(input.normal);
    if (dot(N, outward) < 0.0f) { N = -N; }
    const float rib = sin(theta * LensRibs);
    N = normalize(N + around * rib * RibDepth);

    const float3 V = normalize(g_EyePos - P);
    const float3 rayIn = refract(-V, N, 1.0f / LensIor);
    const float3 D = dot(rayIn, rayIn) > 1e-6f ? normalize(rayIn) : -V;

    // 시선의 축 수직 성분으로 원통 계산
    const float3 d = D - dot(D, axisDir) * axisDir;
    const float a = max(dot(d, d), 1e-5f);
    const float tClosest = max(-dot(radial, d) / a, 0.0f);
    const float dMin = length(radial + tClosest * d) / lensRadius;

    // 뒤쪽 벽(렌즈 반대편 안쪽)에 닿는 지점
    const float b = 2.0f * dot(radial, d);
    const float c = dot(radial, radial) - lensRadius * lensRadius;
    const float tExit = max((-b + sqrt(max(b * b - 4.0f * a * c, 0.0f))) / (2.0f * a), 0.0f);
    const float3 exitRadial = radial + tExit * d;
    const float thetaExit = atan2(dot(exitRadial, b2), dot(exitRadial, b1));

    // 높이: 렌즈 옆면 UV v가 아래 0.333 ~ 위 0.167 (렌즈 높이 = 반지름의 1.39배)
    const float v = input.uv.y > 0.5f ? 1.0f - input.uv.y : input.uv.y; // V가 뒤집혀 들어와도 같은 값
    const float h0 = saturate((0.333f - v) / 0.166f);
    const float axial = dot(D, axisDir) / (LensHeight * lensRadius);
    const float hClosest = h0 + axial * tClosest;
    const float hExit = h0 + axial * tExit;

    // 전구: 렌즈 가운데 세로 캡슐 (높이 0.3 ~ 0.7)
    const float overHeight = max(abs(hClosest - 0.5f) - BulbHalfHeight, 0.0f) * LensHeight;
    const float bulbDist = sqrt(dMin * dMin + overHeight * overHeight);
    const float core = saturate((CoreRadius - bulbDist) / 0.16f + 0.5f); // 플라스틱 너머라 가장자리가 흐릿하다
    const float halo = exp(-(bulbDist * bulbDist) / (HaloRadius * HaloRadius));

    // 뒤쪽 안벽의 반사판 골. 위아래 뚜껑 안쪽은 어둡게
    const float ribWave = 0.45f + 0.55f * cos(thetaExit * ReflectorRibs);
    const float onCap = (hExit > 1.0f || hExit < 0.0f) ? 0.25f : 1.0f;
    const float reflector = ribWave * ribWave * exp(-abs(hExit - 0.5f) * 2.2f) * onCap;

    const float4 tex = g_Tex[0].Sample(g_SamplerAnisoWrap, input.uv);
    const float texLum = dot(tex.rgb, float3(0.2126f, 0.7152f, 0.0722f));

    const float NoV = saturate(dot(N, V));
    const float fresnel = 0.04f + 0.96f * pow(1.0f - NoV, 5.0f);

    const float3 hue = obj_Col.rgb / max(max(obj_Col.r, obj_Col.g), max(obj_Col.b, 1e-3f));
    const float3 hot = lerp(hue, float3(1.0f, 0.75f, 0.55f), 0.45f);

    const float emissiveScale = dot(g_Tex[3].SampleLevel(g_SamplerLinearClamp, float2(0.5f, 0.5f), 10).rgb, 1.0f / 3.0f);
    const float strength = GlowStrength * obj_Emission * lerp(1.0f, 2.0f, saturate(emissiveScale));

    // 비쳐 보이는 안쪽 (전구, 번짐, 반사판)
    const float3 seen = hot * core * 2.2f + hue * (halo * 0.45f + reflector * 0.2f + 0.03f);
    // 플라스틱 안에서 퍼진 빛: 전구 높이에 가까울수록, 정면일수록 밝다
    const float hOff = (h0 - 0.5f) * LensHeight;
    const float scatter = exp(-(hOff * hOff) / 0.8f) * (0.55f + 0.45f * NoV);
    const float3 diffused = hue * scatter * 0.9f + hot * pow(scatter, 4.0f) * 0.5f;

    float3 glow = lerp(seen, diffused, PlasticDiffusion);
    glow *= (1.0f - fresnel) * lerp(0.7f, 1.1f, texLum);

    LensSurface s;
    s.albedo = obj_Col.rgb * tex.rgb * 0.5f;
    s.normal = N;
    s.rough = PlasticRough;
    s.emission = glow * strength;
    return s;
}

#if defined(OUTPUT_DEPTHONLY)

void PSMain(float4 position : SV_POSITION, float2 uv : TEXCOORD0)
{
}

#elif defined(OUTPUT_GBUFFER)

struct PSOutput
{
    float4 albedo   : SV_TARGET0;
    float4 normal   : SV_TARGET1;
    float4 orm      : SV_TARGET2;
    float4 emission : SV_TARGET3;
};

PSOutput PSMain(PSInput input)
{
    const LensSurface s = EvaluateLens(input);
    PSOutput o;
    o.albedo   = float4(s.albedo, 0.0f);
    o.normal   = float4(s.normal * 0.5f + 0.5f, 0.0f);
    o.orm      = float4(1.0f, s.rough, 0.0f, (float)obj_ShadowPreset);
    o.emission = float4(s.emission, 0.0f);
    return o;
}

#else

float4 PSMain(PSInput input) : SV_TARGET
{
    const LensSurface s = EvaluateLens(input);
    const float3 V = normalize(g_EyePos - input.worldPos);
    const float ao = ScreenAO(input.position.xy);
    const float3 color = ShadeSurface(input.worldPos, s.normal, V, s.albedo, s.rough, 0.0f, ao, input.normal) + s.emission;
    return float4(color, 1.0f);
}

#endif
