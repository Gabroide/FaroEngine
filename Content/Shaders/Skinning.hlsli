// Skinning.hlsli — deformar un vértice con los huesos que lo mueven (13A).
//
// Lo usan las variantes *Skinned.hlsl, que definen FARO_SKINNED e incluyen el shader de siempre: el
// sombreado de un personaje es el mismo que el de una pared, solo cambia de dónde sale el vértice.

// Una matriz por entrada de FSkeletalMeshData::Joints. El tamaño es MaxSkinJoints (MeshData.h).
cbuffer FBoneConstants : register(b3)
{
    row_major float4x4 BoneMatrices[256];
};

float4x4 GetSkinMatrix(uint4 Joints, float4 Weights)
{
    return BoneMatrices[Joints.x] * Weights.x + BoneMatrices[Joints.y] * Weights.y + BoneMatrices[Joints.z] * Weights.z +
           BoneMatrices[Joints.w] * Weights.w;
}
