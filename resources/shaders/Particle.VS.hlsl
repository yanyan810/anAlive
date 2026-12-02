#include "Particle.hlsli"
#include "ParticleVertex.hlsli"

VertexShaderOutput main(VertexShaderInput input, uint32_t instanceId : SV_InstanceID,
    out float2 streakDepthClip : SV_ClipDistance0) {
    VertexShaderOutput output;
    Particle particle = gParticles[instanceId];
    if (attachedToMuzzle != 0) {
        particle.translate += float3(muzzleX, muzzleY, muzzleZ);
        particle.emissionDirection = float3(muzzleDirectionX, muzzleDirectionY, muzzleDirectionZ);
        particle.scale.xy *= muzzleSizeMultiplier;
    }
    float32_t4x4 worldMatrix = MakeParticleBillboard(particle);

    output.localEye = 0.0f;
    bool worldStreak = (drawFlags & kParticleWorldStreak) != 0;
    if (worldStreak) {
        output.localEye = particle.emissionDirection; // Glow RGB for world streaks.
    } else if ((drawFlags & kParticleFlameGlow) != 0) {
        float3 eye = (cameraSpace != 0 ? float3(0.0f, 0.0f, 0.0f) : gPerView.cameraPosition.xyz) - particle.translate;
        float3 localEye = float3(dot(eye, worldMatrix[0].xyz), dot(eye, worldMatrix[1].xyz),
            dot(eye, worldMatrix[2].xyz));
        output.localEye = localEye / max(particle.scale, 0.00001f);
    }

    output.position = ProjectParticleVertex(input.position, particle, worldMatrix);
    // The shared particle rasterizer disables depth clipping. Clip world ribbons
    // in homogeneous space before the perspective divide can stretch them.
    streakDepthClip = worldStreak ? float2(output.position.z, output.position.w - output.position.z) : float2(1.0f, 1.0f);
    output.texcoord = input.texcoord;
    output.streakAlong = 1.0f - input.texcoord.y;
    output.color = particle.color;
    output.drawFlags = drawFlags;
    output.localPosition = input.position.xyz;
    output.age = particle.currentTime;
    if ((drawFlags & kParticleFlameFacets) != 0) {
        // Per-face emissive variation makes the volume readable without scene lighting.
        float angle = saturate(dot(input.normal, normalize(float3(-0.65f, -0.26f, -0.7f))));
        output.color.rgb *= lerp(0.69f, 1.0f, angle);
    }
    return output;
}
