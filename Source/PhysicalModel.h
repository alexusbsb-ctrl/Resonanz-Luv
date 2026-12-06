#pragma once
#include <cmath>
#include <algorithm>

// Modelos fisicos simplificados de componentes analogicos.
namespace rz
{
inline float flushDenormal (float x) noexcept { return std::abs (x) < 1.0e-20f ? 0.0f : x; }
inline float sanitize (float x) noexcept { return std::isfinite (x) ? flushDenormal (x) : 0.0f; }

// Transformador: histerese magnetica (modelo Jiles-Atherton simplificado) + saturacao do nucleo.
struct TransformerModel
{
    float m = 0.0f, prevIn = 0.0f, drive = 1.0f, amount = 0.0f;
    void reset() { m = prevIn = 0.0f; }
    float process (float x) noexcept
    {
        if (amount <= 0.0f) return x;
        const float h = x * drive;
        const float dh = h - prevIn; prevIn = h;
        const float man = std::tanh (h);                 // magnetizacao anisteretica
        const float k = 0.35f;                           // coercividade
        const float dir = dh >= 0.0f ? 1.0f : -1.0f;
        m += (man - m) * std::min (1.0f, std::abs (dh) / k + 0.02f) * (1.0f + 0.1f * dir);
        m = sanitize (m);
        const float wet = (0.7f * man + 0.3f * m) / std::max (1.0f, drive * 0.8f);
        return x + amount * (wet - x);
    }
};

// Diodo (equacao de Shockley, par antiparalelo) para o clipper fisico.
inline float diodeClip (float x, float ceiling) noexcept
{
    // Par antiparalelo: corrente de Shockley assimetrica suave, normalizada ao ceiling.
    const float u = x / ceiling;
    const float pos = 1.0f - std::exp (-std::max (u, 0.0f) * 1.2f);
    const float neg = 1.0f - std::exp (-std::max (-u, 0.0f) * 1.25f);
    const float y = (pos - neg) / (1.0f - std::exp (-1.2f));
    return std::clamp (0.5f * (y + std::tanh (u)), -1.0f, 1.0f) * ceiling;
}

// Envelope tipo valvula/opto: resistor dependente de luz com memoria termica.
struct OptoEnvelope
{
    float env = 0.0f, mem = 0.0f, att = 0.0f, rel = 0.0f;
    void setup (double sr, float attMs, float relMs)
    {
        att = (float) std::exp (-1.0 / (sr * attMs * 0.001));
        rel = (float) std::exp (-1.0 / (sr * relMs * 0.001));
    }
    float process (float target) noexcept
    {
        mem = 0.9995f * mem + 0.0005f * target;             // memoria do LDR
        const float r = rel * (1.0f - 0.3f * std::min (mem, 1.0f));
        env = target > env ? att * env + (1 - att) * target : r * env + (1 - r) * target;
        return env = flushDenormal (env);
    }
};
}
