// メッシュ描画のピクセルシェーダー

// 頂点シェーダーと同じ並び
struct PsInput{
    float4 Position : SV_Position;
    float3 Normal : NORMAL;
};

// 光源へ向かう向き
static const float3 ToLight = normalize(float3(0.4f,0.8f,0.6f));
static const float3 BaseColor = float3(0.8f,0.75f,0.7f);

// 環境光の明るさ
static const float Ambient = 0.25f;

float4 main(PsInput Input) : SV_Target{
    // 補間された法線は長さが1からずれるので正規化し直す
    const float3 Normal = normalize(Input.Normal);

    // 光の向きと面の向きが近いほど明るくする
    const float Diffuse = saturate(dot(Normal,ToLight));
    const float3 Color = BaseColor * (Ambient + (1.0f - Ambient) * Diffuse);
    return float4(Color,1.0f);
}
