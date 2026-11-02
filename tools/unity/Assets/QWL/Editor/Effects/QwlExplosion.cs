// A fire explosion on the ground, set off by a strike from above (View.Ground:
// Y up, the floor at y = 0).
//
//   0.00  a glow gathers on the floor
//   0.33  the strike: a manga bolt, full length at once, jumping between shapes, cut after a few frames
//   0.35  impact: flash; a sharp ring races out along the floor, a soft one behind, the floor swirls and glows
//   0.35  fireball and fire licks thrown out, tongues rising; sparks fly
//   0.41  smoke pushed out along the floor, lit warm by the fire, cooling as it slows and spreads
//   0.55  twinkles in the fire, embers drifting up, dust rolling along the floor
//   2.55  the last smoke gone
//
// Light (fire, flash, sparks) is added; matter (smoke, dust) is blended and
// drawn first, so the fire burns in front of its own smoke.
using UnityEngine;
using static QwlFx;

public static class QwlExplosion
{
    const string Name = "explosion";
    const float Impact = 0.35f;   // the strike, and the blast it sets off

    static readonly Color Soot = new Color(0.44f, 0.4f, 0.38f);   // light enough to read as smoke, not mud, on the dark page
    static readonly Color SmokeLit = new Color(0.85f, 0.45f, 0.2f);
    static readonly Color HotWhite = new Color(1f, 0.92f, 0.78f);

    const float StrikeTop = 6f;     // above the frame's top: the strike comes out of the sky
    const float StrikeLife = 0.14f; // on for a few frames, then cut

    // One layer of the strike: hangs from StrikeTop to the floor at full length from
    // its first frame and jumps between the sheet's four shapes every couple of
    // frames; a second hit 0.1 s after the first. Core and rim run the same frames
    // (no random start), so they line up.
    static void StrikeLayer(Transform root, string layer, string tex, float glow, Color c)
    {
        var m = Material(Name, layer, tex).Glow(glow);
        var ps = Layer(root, layer, m, Impact - 0.02f, 0.15f);
        ps.transform.localPosition = new Vector3(0f, StrikeTop / 2, 0f);   // centred: spans the floor to StrikeTop
        var main = ps.main;
        main.startLifetime = StrikeLife;
        main.startSize3D = true;
        main.startSizeX = 3.2f;
        main.startSizeY = StrikeTop;
        main.startSizeZ = 1f;
        ps.emission.SetBursts(new[] { new ParticleSystem.Burst(0f, 1), new ParticleSystem.Burst(0.09f, 1) });
        Sheet(ps, 2, 2, 2, false);
        ps.GetComponent<ParticleSystemRenderer>().renderMode = ParticleSystemRenderMode.VerticalBillboard;
        ColorOverLife(ps, Grad(new[] { c, c }, new[] { 0f, 1f }, new[] { 0f, 0.9f, 1f }, new[] { 1f, 1f, 0f }));   // a cut, not a fade
    }

    // The strike the blast comes from: flat and graphic, a coloured rim round a white core.
    static void Strike(Transform root)
    {
        StrikeLayer(root, "strikerim", "T_Manga_Rim", 1.6f, Accent);
        StrikeLayer(root, "strikecore", "T_Manga_Core", 1.8f, White);
    }

    public static GameObject Build()
    {
        var root = new GameObject(Name).transform;

        // the gathering: a glow swelling on the floor
        {
            var m = Material(Name, "gather", "T_Glow").Glow(2.5f);
            var ps = Layer(root, "gather", m, 0f, 0.05f);
            var main = ps.main;
            main.startLifetime = Impact + 0.04f;
            main.startSize = 2.2f;
            Burst(ps, 1);
            ps.GetComponent<ParticleSystemRenderer>().renderMode = ParticleSystemRenderMode.HorizontalBillboard;
            SizeOverLife(ps, Curve(1f, 0f, 0.15f, 1f, 1f));
            ColorOverLife(ps, Grad(new[] { Amber, White }, new[] { 0f, 1f }, new[] { 0f, 1f }, new[] { 0.4f, 1f }));
        }

        Strike(root);

        // the flash
        {
            var m = Material(Name, "flash", "T_Glow").Glow(4f);
            var ps = Layer(root, "flash", m, Impact, 0.05f);
            ps.transform.localPosition = new Vector3(0f, 0.6f, 0f);
            var main = ps.main;
            main.startLifetime = 0.22f;
            main.startSize = 5.5f;
            Burst(ps, 1);
            SizeOverLife(ps, Curve(1f, 0f, 0.4f, 0.25f, 1f, 1f, 1f));
            ColorOverLife(ps, Grad(new[] { White, Amber }, new[] { 0f, 1f }, new[] { 0f, 0.35f, 1f }, new[] { 1f, 0.45f, 0f }));
        }

        // the shockwave: the floor lit and swirling, a sharp ring racing out along it, a soft one behind
        {
            var gm = Material(Name, "floorglow", "T_Glow").Glow(1.4f);
            var glow = Layer(root, "floorglow", gm, Impact, 0.05f);
            glow.transform.localPosition = new Vector3(0f, 0.02f, 0f);
            var glm = glow.main;
            glm.startLifetime = 0.9f;
            glm.startSize = 5.2f;
            Burst(glow, 1);
            glow.GetComponent<ParticleSystemRenderer>().renderMode = ParticleSystemRenderMode.HorizontalBillboard;
            SizeOverLife(glow, Curve(1f, 0f, 0.5f, 0.3f, 1f, 1f, 1f));
            ColorOverLife(glow, Grad(new[] { Amber, Accent }, new[] { 0f, 1f }, new[] { 0f, 1f }, new[] { 0.9f, 0f }));

            var wm = Material(Name, "swirl", "T_Streaks").Glow(1.8f);
            var swirl = Layer(root, "swirl", wm, Impact, 0.05f);
            swirl.transform.localPosition = new Vector3(0f, 0.04f, 0f);
            var swm = swirl.main;
            swm.startLifetime = 0.6f;
            swm.startSize = 6f;
            swm.startRotation = Range(0f, 2 * Mathf.PI);
            Burst(swirl, 1);
            swirl.GetComponent<ParticleSystemRenderer>().renderMode = ParticleSystemRenderMode.HorizontalBillboard;
            var spin = swirl.rotationOverLifetime;
            spin.enabled = true;
            spin.z = 0.8f;
            SizeOverLife(swirl, Curve(1f, 0f, 0.35f, 0.4f, 0.9f, 1f, 1.05f));
            ColorOverLife(swirl, Grad(new[] { White, Amber }, new[] { 0f, 1f }, new[] { 0f, 0.3f, 1f }, new[] { 1f, 0.85f, 0f }));

            var sm = Material(Name, "shock", "T_Shock").Glow(2.2f).Clamp1().CustomData()
                .Dissolve("T_Noise", 0.6f, 0f, Color.black);
            sm.m.SetTextureScale("_DissolveTex", new Vector2(0.5f, 0.5f));   // broad soft thinning, not fragments
            var shock = Layer(root, "shock", sm, Impact + 0.01f, 0.05f);
            shock.transform.localPosition = new Vector3(0f, 0.05f, 0f);
            var shm = shock.main;
            shm.startLifetime = 0.5f;
            shm.startSize = 7.4f;
            Burst(shock, 1);
            shock.GetComponent<ParticleSystemRenderer>().renderMode = ParticleSystemRenderMode.HorizontalBillboard;
            SizeOverLife(shock, Curve(1f, 0f, 0.08f, 0.35f, 0.75f, 1f, 1f));
            // thinned a little, faded out by its alpha: dissolved to the end it scatters into fragments
            DissolveOverLife(shock, Curve(1f, 0f, -0.3f, 1f, 0.25f));
            ColorOverLife(shock, Grad(new[] { White, Amber, Accent }, new[] { 0f, 0.4f, 1f }, new[] { 0f, 0.35f, 1f }, new[] { 1f, 0.8f, 0f }));

            var rm = Material(Name, "softring", "T_Ring").Glow(1.4f);
            var soft = Layer(root, "softring", rm, Impact + 0.05f, 0.05f);
            soft.transform.localPosition = new Vector3(0f, 0.04f, 0f);
            var srm = soft.main;
            srm.startLifetime = 0.75f;
            srm.startSize = 6.8f;
            Burst(soft, 1);
            soft.GetComponent<ParticleSystemRenderer>().renderMode = ParticleSystemRenderMode.HorizontalBillboard;
            SizeOverLife(soft, Curve(1f, 0f, 0.1f, 0.4f, 0.8f, 1f, 1f));
            ColorOverLife(soft, Grad(new[] { Amber, Accent }, new[] { 0f, 1f }, new[] { 0f, 0.3f, 1f }, new[] { 0.8f, 0.5f, 0f }));
        }

        // smoke pushed out along the floor by the blast: lit warm, cooling as it slows and spreads
        for (int i = 0; i < 2; i++)
        {
            var m = Material(Name, "smoke" + i, i == 0 ? "T_Smoke01" : "T_Smoke02").Blended().Clamp1().CustomData()
                .Dissolve("T_Noise", 0.6f, 0f, Color.black)
                .Distort("T_Noise", 0.03f, new Vector2(0.03f, 0.12f));
            m.m.SetTextureScale("_DissolveTex", new Vector2(0.45f, 0.45f));   // big soft breakup, not pixel grit
            var ps = Layer(root, "smoke" + i, m, Impact + 0.04f + 0.04f * i, 0.1f);
            ps.transform.localPosition = new Vector3(0f, 0.35f, 0f);
            var main = ps.main;
            main.startSpeed = i == 0 ? Range(3f, 4.6f) : Range(1.4f, 2.5f);   // an outer rolling ring, a slower inner one
            main.startLifetime = Range(1.2f, 1.7f);
            main.startSize = Range(1f, 1.5f);
            main.startRotation = Range(0f, 2 * Mathf.PI);
            main.gravityModifier = -0.03f;
            var em = ps.emission;
            em.SetBursts(new[] { new ParticleSystem.Burst(0f, (short)(i == 0 ? 16 : 10)) });
            FloorRing(ps, 0.5f, 0f);
            Drag(ps, 3.4f);   // pushed out hard, then stalls and spreads: stays on the floor in frame
            SizeOverLife(ps, Curve(1f, 0f, 0.5f, 0.4f, 1.15f, 1f, 1.4f));
            var rot = ps.rotationOverLifetime;
            rot.enabled = true;
            rot.z = Range(-0.35f, 0.35f);
            // thinned by the dissolve, gone by its alpha: a dissolve to the end crumbles into dark grit
            DissolveOverLife(ps, Curve(1f, 0f, -0.3f, 0.5f, -0.15f, 1f, 0.35f));
            ColorOverLife(ps, Grad(new[] { SmokeLit, SmokeLit, Soot }, new[] { 0f, 0.12f, 0.5f }, new[] { 0f, 0.1f, 0.45f, 1f }, new[] { 0f, 0.9f, 0.6f, 0f }));
        }

        // dust rolling out along the floor
        {
            var m = Material(Name, "dust", "T_Smoke02").Blended().Clamp1().CustomData()
                .Dissolve("T_Noise", 0.6f, 0f, Color.black);
            m.m.SetTextureScale("_DissolveTex", new Vector2(0.45f, 0.45f));
            var ps = Layer(root, "dust", m, Impact + 0.03f, 0.05f);
            ps.transform.localPosition = new Vector3(0f, 0.25f, 0f);
            var main = ps.main;
            main.startSpeed = Range(3.5f, 5.5f);
            main.startLifetime = Range(0.6f, 0.9f);
            main.startSize = Range(0.8f, 1.2f);
            main.startRotation = Range(0f, 2 * Mathf.PI);
            Burst(ps, 16);
            FloorRing(ps, 0.4f, 0f);
            Drag(ps, 3.2f);
            SizeOverLife(ps, Curve(1f, 0f, 0.6f, 1f, 1.5f));
            DissolveOverLife(ps, Curve(1f, 0f, -0.3f, 0.5f, -0.1f, 1f, 0.35f));
            ColorOverLife(ps, Grad(new[] { SmokeLit, Soot }, new[] { 0f, 0.6f }, new[] { 0f, 0.15f, 1f }, new[] { 0f, 0.4f, 0f }));
        }

        // the fireball: rolling billows swelling out of the impact
        {
            var m = Material(Name, "fireball", "T_Explosion").Glow(2f).Clamp1().CustomData()
                .Dissolve("T_Noise", 0.3f, 0.08f, new Color(2.5f, 0.8f, 0.15f, 1f))
                .Distort("T_Noise", 0.06f, new Vector2(0.1f, 0.35f));
            var ps = Layer(root, "fireball", m, Impact, 0.05f);
            ps.transform.localPosition = new Vector3(0f, 0.7f, 0f);
            var main = ps.main;
            main.startSpeed = Range(0.6f, 1.6f);
            main.startLifetime = Range(0.55f, 0.85f);
            main.startSize = Range(1.6f, 2.4f);
            main.startRotation = Range(0f, 2 * Mathf.PI);
            main.gravityModifier = -0.25f;
            Burst(ps, 6);
            Dome(ps, 0.3f);
            Drag(ps, 2.5f);
            SizeOverLife(ps, Curve(1f, 0f, 0.45f, 0.3f, 0.95f, 1f, 1.15f));
            DissolveOverLife(ps, Curve(1f, 0f, -0.2f, 0.3f, 0.05f, 1f, 1.05f));
            ColorOverLife(ps, Grad(new[] { White, Amber, Accent, Deep }, new[] { 0f, 0.15f, 0.45f, 1f }, new[] { 0f, 0.7f, 1f }, new[] { 1f, 1f, 0f }));
        }

        // the fire's glow left inside the smoke: lights it from within as the flames die
        {
            var m = Material(Name, "innerglow", "T_Glow").Glow(1.6f);
            var ps = Layer(root, "innerglow", m, Impact + 0.25f, 0.05f);
            ps.transform.localPosition = new Vector3(0f, 1.1f, 0f);
            var main = ps.main;
            main.startLifetime = 1.1f;
            main.startSize = 3.6f;
            main.gravityModifier = -0.12f;
            Burst(ps, 1);
            SizeOverLife(ps, Curve(1f, 0f, 0.8f, 1f, 1.2f));
            ColorOverLife(ps, Grad(new[] { Amber, Accent, Deep }, new[] { 0f, 0.4f, 1f }, new[] { 0f, 0.1f, 0.5f, 1f }, new[] { 0f, 0.7f, 0.35f, 0f }));
        }

        // fire licks thrown out, and tongues climbing out of the middle
        {
            var m = Material(Name, "licks", "T_Fire01").Glow(2f).Clamp1().CustomData()
                .Dissolve("T_Noise", 0.3f, 0.08f, new Color(2.5f, 0.8f, 0.15f, 1f))
                .Distort("T_Noise", 0.07f, new Vector2(0.05f, 0.5f));
            var ps = Layer(root, "licks", m, Impact, 0.05f);
            ps.transform.localPosition = new Vector3(0f, 0.4f, 0f);
            var main = ps.main;
            main.startSpeed = Range(2.5f, 5f);
            main.startLifetime = Range(0.4f, 0.65f);
            main.startSize = Range(1.1f, 1.8f);
            main.startRotation = Range(-0.5f, 0.5f);
            Burst(ps, 10);
            Dome(ps, 0.4f);
            Drag(ps, 3.5f);
            SizeOverLife(ps, Curve(1f, 0f, 0.6f, 1f, 1.2f));
            DissolveOverLife(ps, Curve(1f, 0f, -0.2f, 0.35f, 0.1f, 1f, 1.05f));
            ColorOverLife(ps, Grad(new[] { White, Amber, Accent, Deep }, new[] { 0f, 0.2f, 0.55f, 1f }, new[] { 0f, 0.7f, 1f }, new[] { 1f, 1f, 0f }));

            var tm = Material(Name, "tongues", "T_Fire02").Glow(1.8f).Clamp1().CustomData()
                .Dissolve("T_Noise", 0.3f, 0.08f, new Color(2.5f, 0.8f, 0.15f, 1f))
                .Distort("T_Noise", 0.08f, new Vector2(0.05f, 0.6f));
            var tongues = Layer(root, "tongues", tm, Impact + 0.05f, 0.25f);
            tongues.transform.localPosition = new Vector3(0f, 0.9f, 0f);
            var tmain = tongues.main;
            tmain.startSpeed = Range(0.5f, 1.2f);
            tmain.startLifetime = Range(0.45f, 0.7f);
            tmain.startSize = Range(1.2f, 2f);
            tmain.startRotation = Range(-0.25f, 0.25f);
            tmain.gravityModifier = -0.5f;
            var tem = tongues.emission;
            tem.rateOverTime = 26f;
            Dome(tongues, 0.6f);
            SizeOverLife(tongues, Curve(1f, 0f, 0.5f, 1f, 1.1f));
            DissolveOverLife(tongues, Curve(1f, 0f, -0.2f, 0.4f, 0.1f, 1f, 1.05f));
            ColorOverLife(tongues, Grad(new[] { White, Amber, Accent }, new[] { 0f, 0.25f, 1f }, new[] { 0f, 0.15f, 0.7f, 1f }, new[] { 0f, 1f, 1f, 0f }));
        }

        // sparks: fast, stretched, arcing down
        {
            var m = Material(Name, "sparks", "T_Glow").Glow(2f);
            var ps = Layer(root, "sparks", m, Impact, 0.05f);
            ps.transform.localPosition = new Vector3(0f, 0.5f, 0f);
            var main = ps.main;
            main.startSpeed = Range(6f, 14f);
            main.startLifetime = Range(0.5f, 1.1f);
            main.startSize = Range(0.05f, 0.11f);
            main.gravityModifier = 1.1f;
            Burst(ps, 55);
            Dome(ps, 0.3f);
            Drag(ps, 1.8f);
            ColorOverLife(ps, Grad(new[] { White, Amber, Accent }, new[] { 0f, 0.15f, 0.6f }, new[] { 0f, 0.7f, 1f }, new[] { 1f, 1f, 0f }));
            var r = ps.GetComponent<ParticleSystemRenderer>();
            r.renderMode = ParticleSystemRenderMode.Stretch;
            r.velocityScale = 0.06f;
            r.lengthScale = 1.2f;
        }

        // twinkles in the fire
        {
            var m = Material(Name, "twinkles", "T_Star").Glow(2.5f);
            var ps = Layer(root, "twinkles", m, Impact + 0.15f, 0.9f);
            ps.transform.localPosition = new Vector3(0f, 1f, 0f);
            var main = ps.main;
            main.startLifetime = Range(0.18f, 0.35f);
            main.startSize = Range(0.5f, 1.1f);
            main.startRotation = Range(-0.2f, 0.2f);
            var em = ps.emission;
            em.rateOverTime = 11f;
            Sphere(ps, 1.4f);
            SizeOverLife(ps, Curve(1f, 0f, 0.2f, 0.4f, 1f, 1f, 0.3f));
            ColorOverLife(ps, Grad(new[] { White, White }, new[] { 0f, 1f }, new[] { 0f, 0.3f, 1f }, new[] { 0f, 1f, 0f }));
        }

        // embers drifting up out of the smoke
        {
            var m = Material(Name, "embers", "T_Glow").Glow(2.5f);
            var ps = Layer(root, "embers", m, Impact + 0.2f, 1.1f);
            ps.transform.localPosition = new Vector3(0f, 0.8f, 0f);
            var main = ps.main;
            main.startLifetime = Range(0.6f, 0.9f);
            main.startSize = Range(0.04f, 0.09f);
            main.startColor = new ParticleSystem.MinMaxGradient(Amber, Ember);
            var em = ps.emission;
            em.rateOverTime = 30f;
            Sphere(ps, 1.2f);
            var vel = ps.velocityOverLifetime;
            vel.enabled = true;
            vel.space = ParticleSystemSimulationSpace.Local;
            vel.x = Range(-0.3f, 0.3f);
            vel.y = Range(0.9f, 1.8f);
            vel.z = Range(-0.3f, 0.3f);
            var n = ps.noise;
            n.enabled = true;
            n.strength = 0.5f;
            n.frequency = 0.9f;
            ColorOverLife(ps, Grad(new[] { White, White }, new[] { 0f, 1f }, new[] { 0f, 0.2f, 0.6f, 1f }, new[] { 0f, 1f, 1f, 0f }));
        }
        return root.gameObject;
    }
}
