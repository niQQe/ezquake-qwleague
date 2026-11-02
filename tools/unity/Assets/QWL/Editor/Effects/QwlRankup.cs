// Rank up, built the VFX Essential way: Shuriken layers whose materials burn
// (dissolve driven over each particle's life by Custom Data), lick (UV
// distortion) and glow (HDR emission into bloom). Impact at Impact seconds.
using UnityEngine;
using static QwlFx;

public static class QwlRankup
{
    const string Name = "rankup-unity";
    const float Impact = 0.4f;

    public static GameObject Build()
    {
        var root = new GameObject(Name).transform;

        // the gathering: sparks rushing in from a ring
        {
            var m = Material(Name, "gather", "T_Glow").Glow(2.5f);
            var ps = Layer(root, "gather", m, 0f, 0.3f);
            var main = ps.main;
            main.startSpeed = -9f;
            main.startLifetime = 0.36f;
            main.startSize = Range(0.12f, 0.2f);
            main.startColor = new ParticleSystem.MinMaxGradient(Gold, White);
            var em = ps.emission;
            em.rateOverTime = 90f;
            Circle(ps, 3.3f, 0f);
            ColorOverLife(ps, Grad(new[] { White, White }, new[] { 0f, 1f }, new[] { 0f, 0.25f, 0.85f, 1f }, new[] { 0f, 1f, 1f, 0f }));
            var r = ps.GetComponent<ParticleSystemRenderer>();
            r.renderMode = ParticleSystemRenderMode.Stretch;
            r.velocityScale = 0.07f;
            r.lengthScale = 1f;
        }

        // the charge: a glow swelling at the centre
        {
            var m = Material(Name, "charge", "T_Glow").Glow(2.5f);
            var ps = Layer(root, "charge", m, 0f, Impact);
            var main = ps.main;
            main.startLifetime = Impact + 0.02f;
            main.startSize = 1.6f;
            Burst(ps, 1);
            SizeOverLife(ps, Curve(1f, 0f, 0.2f, 1f, 1f));
            ColorOverLife(ps, Grad(new[] { Gold, White }, new[] { 0f, 1f }, new[] { 0f, 1f }, new[] { 0.6f, 1f }));
        }

        // the flash and its star
        {
            var m = Material(Name, "flash", "T_Glow").Glow(6f);
            var ps = Layer(root, "flash", m, Impact, 0.1f);
            var main = ps.main;
            main.startLifetime = 0.3f;
            main.startSize = 6.5f;
            Burst(ps, 1);
            SizeOverLife(ps, Curve(1f, 0f, 0.35f, 0.3f, 1f, 1f, 1f));
            ColorOverLife(ps, Grad(new[] { White, Gold }, new[] { 0f, 1f }, new[] { 0f, 0.3f, 1f }, new[] { 1f, 0.35f, 0f }));

            var fm = Material(Name, "star", "T_Flare").Glow(3f);
            var star = Layer(root, "star", fm, Impact, 0.1f);
            var sm = star.main;
            sm.startLifetime = 0.35f;
            sm.startSize = 7.5f;
            sm.startRotation = Range(0f, Mathf.PI / 2);
            Burst(star, 1);
            SizeOverLife(star, Curve(1f, 0f, 0.5f, 1f, 1.1f));
            ColorOverLife(star, Grad(new[] { White, Gold }, new[] { 0f, 1f }, new[] { 0f, 1f }, new[] { 1f, 0f }));
        }

        // the burst: fire licks thrown out, burning away from their dark parts in
        {
            var m = Material(Name, "fire", "T_Glow").Glow(1.8f).Clamp1().CustomData()
                .Dissolve("T_Noise", 0.25f, 0.1f, new Color(3f, 0.9f, 0.15f, 1f))
                .Distort("T_Noise", 0.12f, new Vector2(0.15f, 0.45f));
            var ps = Layer(root, "fire", m, Impact, 0.1f);
            var main = ps.main;
            main.startSpeed = Range(2.5f, 6.5f);
            main.startLifetime = Range(0.55f, 0.95f);
            main.startSize = Range(1.3f, 2.4f);
            main.startRotation = Range(0f, 2 * Mathf.PI);
            Burst(ps, 18);
            Circle(ps, 0.3f, 1f);
            Drag(ps, 3f);
            SizeOverLife(ps, Curve(1f, 0f, 0.55f, 1f, 1.25f));
            var rot = ps.rotationOverLifetime;
            rot.enabled = true;
            rot.z = Range(-0.7f, 0.7f);
            DissolveOverLife(ps, Curve(1f, 0f, -0.15f, 0.25f, 0.15f, 1f, 1.05f));
            ColorOverLife(ps, Grad(new[] { White, Amber, Accent, Deep }, new[] { 0f, 0.18f, 0.5f, 1f }, new[] { 0f, 0.8f, 1f }, new[] { 1f, 1f, 0f }));
        }

        // shockwaves: a white one fast, an accent one wider and slower, both breaking up
        for (int i = 0; i < 2; i++)
        {
            var m = Material(Name, "shock" + i, "T_Ring").Glow(i == 0 ? 2.2f : 1.6f).Clamp1().CustomData()
                .Dissolve("T_Noise", 0.15f, 0.06f, new Color(3f, 1.6f, 0.5f, 1f))
                .Distort("T_Noise", 0.04f, new Vector2(0.05f, 0.2f));
            var ps = Layer(root, "shock" + i, m, Impact + 0.03f * i, 0.1f);
            var main = ps.main;
            main.startLifetime = i == 0 ? 0.55f : 0.9f;
            main.startSize = i == 0 ? 8.5f : 9.5f;
            Burst(ps, 1);
            SizeOverLife(ps, Curve(1f, 0f, 0.08f, 0.35f, 0.75f, 1f, 1f));
            DissolveOverLife(ps, Curve(1f, 0f, -0.1f, 0.5f, 0.25f, 1f, 1.05f));
            var c = i == 0 ? White : Accent;
            ColorOverLife(ps, Grad(new[] { c, Accent }, new[] { 0f, 1f }, new[] { 0f, 1f }, new[] { 1f, 0.3f }));
        }

        // sparks: streaks thrown fast, slowing, rising a little as they cool
        {
            var m = Material(Name, "sparks", "T_Glow").Glow(3f);
            var ps = Layer(root, "sparks", m, Impact, 0.1f);
            var main = ps.main;
            main.startSpeed = Range(7f, 16f);
            main.startLifetime = Range(0.4f, 1.0f);
            main.startSize = Range(0.06f, 0.14f);
            main.gravityModifier = -0.15f;
            Burst(ps, 45);
            Circle(ps, 0.2f, 1f);
            Drag(ps, 2.4f);
            ColorOverLife(ps, Grad(new[] { White, Amber, Accent }, new[] { 0f, 0.25f, 1f }, new[] { 0f, 0.7f, 1f }, new[] { 1f, 1f, 0f }));
            var r = ps.GetComponent<ParticleSystemRenderer>();
            r.renderMode = ParticleSystemRenderMode.Stretch;
            r.velocityScale = 0.05f;
            r.lengthScale = 1.5f;
        }

        // the badge's hex: burns in from the cracks, cools, burns away again
        {
            var m = Material(Name, "sigil", "T_Hex").Glow(1.3f).Clamp1().CustomData()
                .Dissolve("T_Cells", 0.06f, 0.1f, new Color(4f, 2f, 0.4f, 1f));
            var ps = Layer(root, "sigil", m, Impact, 0.1f);
            var main = ps.main;
            main.startLifetime = 1.45f;
            main.startSize = 3.3f;
            Burst(ps, 1);
            SizeOverLife(ps, Curve(1f, 0f, 0.92f, 1f, 1.06f));
            DissolveOverLife(ps, Curve(1f, 0f, 1f, 0.08f, -0.1f, 0.6f, -0.1f, 1f, 1.05f));
            ColorOverLife(ps, Grad(new[] { White, Amber, Accent }, new[] { 0f, 0.12f, 0.5f }, new[] { 0f, 1f }, new[] { 1f, 1f }));
        }

        // embers: rising after, drifting on a noise
        {
            var m = Material(Name, "embers", "T_Glow").Glow(2.5f);
            var ps = Layer(root, "embers", m, Impact + 0.1f, 0.7f);
            var main = ps.main;
            main.startLifetime = Range(0.5f, 0.8f);
            main.startSize = Range(0.05f, 0.12f);
            main.startColor = new ParticleSystem.MinMaxGradient(Gold, Ember);
            var em = ps.emission;
            em.rateOverTime = 34f;
            Circle(ps, 2.4f, 1f);
            var vel = ps.velocityOverLifetime;
            vel.enabled = true;
            vel.space = ParticleSystemSimulationSpace.Local;
            vel.x = Range(0f, 0f);
            vel.y = Range(0.8f, 1.8f);
            vel.z = Range(0f, 0f);
            var n = ps.noise;
            n.enabled = true;
            n.strength = 0.5f;
            n.frequency = 0.8f;
            ColorOverLife(ps, Grad(new[] { White, White }, new[] { 0f, 1f }, new[] { 0f, 0.2f, 0.6f, 1f }, new[] { 0f, 1f, 1f, 0f }));
        }
        return root.gameObject;
    }
}
