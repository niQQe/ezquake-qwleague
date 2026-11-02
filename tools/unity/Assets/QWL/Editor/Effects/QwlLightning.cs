// A lightning strike on the ground (View.Ground: Y up, the floor at y = 0).
//
//   0.00  charge: a glow gathering on the floor, arcs crackling
//   0.30  strike: the bolt flickers through its shapes, the column of light around it
//   0.30  impact: flash, shockwave, the ground cracking open and glowing
//   0.50  a second strike down the same channel, shorter
//   0.30  arcs crawl over the ground for a second; sparks fly; a dust plume rises
//   2.00  the cracks cooled, the dust gone
//
// One colour family: white core, electric blue, violet at the edges.
using UnityEngine;
using static QwlFx;

public static class QwlLightning
{
    const string Name = "lightning";
    const float Strike = 0.3f;
    const float BoltHeight = 5.6f;   // from above the frame's top to the floor

    static readonly Color Elec = new Color(0.45f, 0.72f, 1f);
    static readonly Color Violet = new Color(0.55f, 0.42f, 1f);
    static readonly Color DustLit = new Color(0.62f, 0.7f, 0.85f);
    static readonly Color Dust = new Color(0.46f, 0.49f, 0.56f);

    // a strobe: on, dipping, on, dipping, out (a bolt never fades smoothly)
    static Gradient Strobe(Color a, Color b)
    {
        return Grad(new[] { a, b }, new[] { 0f, 1f },
            new[] { 0f, 0.15f, 0.3f, 0.45f, 0.6f, 1f }, new[] { 1f, 0.35f, 1f, 0.5f, 0.9f, 0f });
    }

    // The bolt and the column of light round it: strikes at `at`, again down the
    // same channel 0.2 s later, flickering through the four shapes of T_Bolts
    // from above the frame to the floor. Shared by every effect a strike sets off.
    public static void Bolt(Transform root, string effect, float at, Color core, Color glow)
    {
        var m = Material(effect, "bolt", "T_Bolts").Glow(2.4f);
        var ps = Layer(root, "bolt", m, at, 0.5f);
        ps.transform.localPosition = new Vector3(0f, BoltHeight / 2, 0f);
        var main = ps.main;
        main.startLifetime = 0.3f;
        main.startSize3D = true;
        main.startSizeX = 2.4f;
        main.startSizeY = BoltHeight;
        main.startSizeZ = 1f;
        ps.emission.SetBursts(new[] { new ParticleSystem.Burst(0f, 1), new ParticleSystem.Burst(0.2f, 1) });
        Sheet(ps, 2, 2, 4);
        ps.GetComponent<ParticleSystemRenderer>().renderMode = ParticleSystemRenderMode.VerticalBillboard;
        ColorOverLife(ps, Strobe(core, glow));

        var gm = Material(effect, "column", "T_Glow").Glow(1f);
        var col = Layer(root, "column", gm, at, 0.25f);
        col.transform.localPosition = new Vector3(0f, BoltHeight / 2, 0f);
        var cm = col.main;
        cm.startLifetime = 0.4f;
        cm.startSize3D = true;
        cm.startSizeX = 1.6f;
        cm.startSizeY = BoltHeight * 1.25f;
        cm.startSizeZ = 1f;
        col.emission.SetBursts(new[] { new ParticleSystem.Burst(0f, 1), new ParticleSystem.Burst(0.2f, 1) });
        col.GetComponent<ParticleSystemRenderer>().renderMode = ParticleSystemRenderMode.VerticalBillboard;
        ColorOverLife(col, Strobe(glow, glow));
    }

    public static GameObject Build()
    {
        var root = new GameObject(Name).transform;

        // the charge: a glow gathering on the floor
        {
            var m = Material(Name, "charge", "T_Glow").Glow(2.2f);
            var ps = Layer(root, "charge", m, 0f, 0.05f);
            ps.transform.localPosition = new Vector3(0f, 0.02f, 0f);
            var main = ps.main;
            main.startLifetime = Strike + 0.05f;
            main.startSize = 2.6f;
            Burst(ps, 1);
            ps.GetComponent<ParticleSystemRenderer>().renderMode = ParticleSystemRenderMode.HorizontalBillboard;
            SizeOverLife(ps, Curve(1f, 0f, 0.2f, 1f, 1f));
            ColorOverLife(ps, Grad(new[] { Violet, Elec }, new[] { 0f, 1f }, new[] { 0f, 1f }, new[] { 0.2f, 1f }));
        }

        Bolt(root, Name, Strike, Elec, Violet);

        // impact: the flash, and the shockwave along the floor
        {
            var m = Material(Name, "flash", "T_Glow").Glow(4f);
            var ps = Layer(root, "flash", m, Strike, 0.25f);
            ps.transform.localPosition = new Vector3(0f, 0.4f, 0f);
            var main = ps.main;
            main.startLifetime = 0.25f;
            main.startSize = 4.5f;
            ps.emission.SetBursts(new[] { new ParticleSystem.Burst(0f, 1), new ParticleSystem.Burst(0.2f, 1) });
            SizeOverLife(ps, Curve(1f, 0f, 0.5f, 0.3f, 1f, 1f, 0.9f));
            ColorOverLife(ps, Grad(new[] { White, Elec }, new[] { 0f, 1f }, new[] { 0f, 0.3f, 1f }, new[] { 1f, 0.5f, 0f }));

            var sm = Material(Name, "shock", "T_Shock").Glow(2f).Clamp1().CustomData()
                .Dissolve("T_Noise", 0.6f, 0f, Color.black);
            sm.m.SetTextureScale("_DissolveTex", new Vector2(0.5f, 0.5f));   // broad soft thinning, not fragments
            var shock = Layer(root, "shock", sm, Strike + 0.02f, 0.05f);
            shock.transform.localPosition = new Vector3(0f, 0.03f, 0f);
            var shm = shock.main;
            shm.startLifetime = 0.5f;
            shm.startSize = 6.5f;
            Burst(shock, 1);
            shock.GetComponent<ParticleSystemRenderer>().renderMode = ParticleSystemRenderMode.HorizontalBillboard;
            SizeOverLife(shock, Curve(1f, 0f, 0.1f, 0.4f, 0.8f, 1f, 1f));
            // thinned a little, faded out by its alpha: dissolved to the end it scatters into fragments
            DissolveOverLife(shock, Curve(1f, 0f, -0.3f, 1f, 0.25f));
            ColorOverLife(shock, Grad(new[] { White, Elec, Violet }, new[] { 0f, 0.4f, 1f }, new[] { 0f, 0.35f, 1f }, new[] { 1f, 0.75f, 0f }));
        }

        // the ground cracking open: hot white, cooling through blue to violet, burning away
        {
            var m = Material(Name, "cracks", "T_Cracks").Glow(2.2f).Clamp1().CustomData()
                .Dissolve("T_Noise", 0.6f, 0f, Color.black);
            m.m.SetTextureScale("_DissolveTex", new Vector2(0.5f, 0.5f));
            var ps = Layer(root, "cracks", m, Strike, 0.05f);
            ps.transform.localPosition = new Vector3(0f, 0.02f, 0f);
            var main = ps.main;
            main.startLifetime = 1.5f;
            main.startSize = 4.2f;
            main.startRotation = Range(0f, 2 * Mathf.PI);
            Burst(ps, 1);
            ps.GetComponent<ParticleSystemRenderer>().renderMode = ParticleSystemRenderMode.HorizontalBillboard;
            SizeOverLife(ps, Curve(1f, 0f, 0.85f, 0.15f, 1f, 1f, 1f));
            DissolveOverLife(ps, Curve(1f, 0f, -0.3f, 1f, 0.2f));
            ColorOverLife(ps, Grad(new[] { White, Elec, Violet }, new[] { 0f, 0.2f, 1f }, new[] { 0f, 0.4f, 1f }, new[] { 1f, 0.75f, 0f }));
        }

        // dust thrown up by the strike: blended, lit blue, fading out by its alpha
        {
            var m = Material(Name, "dust", "T_Smoke02").Blended().Clamp1().CustomData()
                .Dissolve("T_Noise", 0.6f, 0f, Color.black)
                .Distort("T_Noise", 0.03f, new Vector2(0.03f, 0.12f));
            m.m.SetTextureScale("_DissolveTex", new Vector2(0.45f, 0.45f));
            var ps = Layer(root, "dust", m, Strike + 0.04f, 0.1f);
            ps.transform.localPosition = new Vector3(0f, 0.3f, 0f);
            var main = ps.main;
            main.startSpeed = Range(1f, 2.2f);
            main.startLifetime = Range(0.9f, 1.3f);
            main.startSize = Range(0.8f, 1.3f);
            main.startRotation = Range(0f, 2 * Mathf.PI);
            main.gravityModifier = -0.04f;
            Burst(ps, 8);
            Dome(ps, 0.5f);
            Drag(ps, 2.6f);
            SizeOverLife(ps, Curve(1f, 0f, 0.55f, 1f, 1.4f));
            var rot = ps.rotationOverLifetime;
            rot.enabled = true;
            rot.z = Range(-0.35f, 0.35f);
            DissolveOverLife(ps, Curve(1f, 0f, -0.3f, 1f, 0.3f));
            ColorOverLife(ps, Grad(new[] { DustLit, Dust }, new[] { 0f, 0.5f }, new[] { 0f, 0.1f, 0.5f, 1f }, new[] { 0f, 0.7f, 0.45f, 0f }));
        }

        // arcs crawling over the ground: the charge before, the crackle after
        for (int i = 0; i < 2; i++)
        {
            bool after = i == 1;
            var m = Material(Name, "arcs" + i, "T_Arc").Glow(2.5f);
            var ps = Layer(root, "arcs" + i, m, after ? Strike : 0.05f, after ? 1.1f : Strike - 0.08f);
            ps.transform.localPosition = new Vector3(0f, 0.25f, 0f);
            var main = ps.main;
            main.startLifetime = Range(0.06f, 0.14f);
            main.startSize = after ? Range(0.6f, 1.4f) : Range(0.4f, 0.8f);
            main.startRotation = Range(0f, 2 * Mathf.PI);
            var em = ps.emission;
            em.rateOverTime = after ? Curve(28f, 0f, 1f, 1f, 0.15f) : new ParticleSystem.MinMaxCurve(22f);
            FloorRing(ps, after ? 1.6f : 0.9f, 1f);
            ColorOverLife(ps, Strobe(White, Elec));
        }

        // sparks: fast, stretched, falling
        {
            var m = Material(Name, "sparks", "T_Glow").Glow(2.2f);
            var ps = Layer(root, "sparks", m, Strike, 0.05f);
            ps.transform.localPosition = new Vector3(0f, 0.3f, 0f);
            var main = ps.main;
            main.startSpeed = Range(4f, 10f);
            main.startLifetime = Range(0.4f, 0.9f);
            main.startSize = Range(0.04f, 0.09f);
            main.gravityModifier = 1.2f;
            ps.emission.SetBursts(new[] { new ParticleSystem.Burst(0f, 45), new ParticleSystem.Burst(0.2f, 20) });
            Dome(ps, 0.3f);
            Drag(ps, 1.6f);
            ColorOverLife(ps, Grad(new[] { White, Elec, Violet }, new[] { 0f, 0.3f, 1f }, new[] { 0f, 0.7f, 1f }, new[] { 1f, 1f, 0f }));
            var r = ps.GetComponent<ParticleSystemRenderer>();
            r.renderMode = ParticleSystemRenderMode.Stretch;
            r.velocityScale = 0.06f;
            r.lengthScale = 1.2f;
        }

        // twinkles and motes left in the air
        {
            var m = Material(Name, "twinkles", "T_Star").Glow(2.2f);
            var ps = Layer(root, "twinkles", m, Strike + 0.1f, 1.1f);
            ps.transform.localPosition = new Vector3(0f, 1.2f, 0f);
            var main = ps.main;
            main.startLifetime = Range(0.15f, 0.3f);
            main.startSize = Range(0.4f, 0.9f);
            var em = ps.emission;
            em.rateOverTime = 9f;
            Sphere(ps, 1.5f);
            SizeOverLife(ps, Curve(1f, 0f, 0.2f, 0.4f, 1f, 1f, 0.3f));
            ColorOverLife(ps, Grad(new[] { White, Elec }, new[] { 0f, 1f }, new[] { 0f, 0.3f, 1f }, new[] { 0f, 1f, 0f }));

            var mm = Material(Name, "motes", "T_Glow").Glow(2.2f);
            var motes = Layer(root, "motes", mm, Strike + 0.15f, 1f);
            motes.transform.localPosition = new Vector3(0f, 0.6f, 0f);
            var mmain = motes.main;
            mmain.startLifetime = Range(0.6f, 0.9f);
            mmain.startSize = Range(0.03f, 0.07f);
            mmain.startColor = new ParticleSystem.MinMaxGradient(Elec, Violet);
            var mem = motes.emission;
            mem.rateOverTime = 26f;
            Sphere(motes, 1.3f);
            var vel = motes.velocityOverLifetime;
            vel.enabled = true;
            vel.space = ParticleSystemSimulationSpace.Local;
            vel.x = Range(-0.3f, 0.3f);
            vel.y = Range(0.6f, 1.4f);
            vel.z = Range(-0.3f, 0.3f);
            ColorOverLife(motes, Grad(new[] { White, White }, new[] { 0f, 1f }, new[] { 0f, 0.2f, 0.6f, 1f }, new[] { 0f, 1f, 1f, 0f }));
        }
        return root.gameObject;
    }
}
