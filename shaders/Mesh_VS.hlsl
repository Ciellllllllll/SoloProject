// メッシュ描画の頂点シェーダー。頂点の位置をカメラから見た画面上の位置へ変換する

// C++からルート定数で毎フレーム受け取る
cbuffer CameraConstants : register(b0){
    float4x4 ViewProjection;
};

// 頂点バッファの1頂点
struct VsInput{
    float3 Position : POSITION;
    float3 Normal : NORMAL;
};

// ピクセルシェーダーへ渡す値
struct VsOutput{
    float4 Position : SV_Position;
    float3 Normal : NORMAL;
};

VsOutput main(VsInput Input){
    VsOutput Output;
    Output.Position = mul(ViewProjection, float4(Input.Position,1.0f));
    Output.Normal = Input.Normal;
    return Output;
}
