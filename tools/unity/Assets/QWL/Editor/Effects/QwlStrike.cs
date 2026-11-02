// A golden strike from the sky (View.Ground: Y up, the floor at y = 0) — after
// excifroge's lightning strike.
//
//   0.05  a soft beam of light opens above the spot
//   0.10  the strike: a crooked golden bolt down the beam, jittering for most of a second
//   0.10  impact: flash, a fan of light spikes, a lens streak, sparkles
//   0.10  the floor: ribbon rings swirling out over a disc of streaming light, arcs
//         crawling across it, rocks thrown up and bouncing
//   0.20  the aftermath: a scorch splat, glowing cracks cooling gold → orange → red,
//         dust puffs settling round the rim and drifting, embers rising
//   3.00  all gone
using UnityEngine;
using static QwlFx;

public static class QwlStrike
{
    const string Name = "strike";
    const float Hit = 0.1f;
    const float SkyTop = 6f;   // above the frame's top

    static readonly Color Sun = new Color(1f, 0.62f, 0.14f);    // deep gold: brighter tips toward yellow on their own
    static readonly Color Orange = new Color(1f, 0.48f, 0.1f);
    static readonly Color Ember = new Color(0.62f, 0.16f, 0.03f);
    static readonly Color ScorchDark = new Color(0.07f, 0.05f, 0.04f);
    static readonly Color DustLit = new Color(0.72f, 0.58f, 0.4f);
    static readonly Color Dust = new Color(0.5f, 0.45f, 0.4f);
    static readonly Color RockDark = new Color(0.14f, 0.12f, 0.11f);

    // a layer flat on the floor
    static ParticleSystem Floor(Transform root, string layer, Mat m, float at, float life, float size, float y)
    {
        var ps = Layer(root, layer, m, at, 0.05f);
        ps.transform.localPosition = new Vector3(0f, y, 0f);
        var main = ps.main;
        main.startLifetime = life;
        main.startSize = size;
        main.startRotation = Range(0f, 2 * Mathf.PI);
        Burst(ps, 1);
        ps.GetComponent<ParticleSystemRenderer>().renderMode = ParticleSystemRenderMode.HorizontalBillboard;
        return ps;
    }

    // a layer hanging from the sky to the floor
    static ParticleSystem Hang(Transform root, string layer, Mat m, float at, float life, float width)
    {
        var ps = Layer(root, layer, m, at, 0.05f);
        ps.transform.localPosition = new Vector3(0f, SkyTop / 2, 0f);   // centred: spans the floor to SkyTop
        var main = ps.main;
        main.startLifetime = life;
        main.startSize3D = true;
        main.startSizeX = width;
        main.startSizeY = SkyTop;
        main.startSizeZ = 1f;
        Burst(ps, 1);
        ps.GetComponent<ParticleSystemRenderer>().renderMode = ParticleSystemRenderMode.VerticalBillboard;
        return ps;
    }

    // Rocks are solid matter, not light: URP's own unlit particle shader, a flat dark colour.
    static QwlFx.Mat RockMaterial()
    {
        string path = QwlVfxSetup.Root + "/Materials/" + Name + "_rocks.mat";
        UnityEditor.AssetDatabase.DeleteAsset(path);
        var m = new Material(Shader.Find("Universal Render Pipeline/Particles/Unlit")) { name = Name + "_rocks" };
        m.SetColor("_BaseColor", Color.white);
        UnityEditor.AssetDatabase.CreateAsset(m, path);
        return new QwlFx.Mat(m);
    }

    public static GameObject Build()
    {
        var root = new GameObject(Name).transform;

        // the beam the strike comes down
        {
            var ps = Hang(root, "beam", Material(Name, "beam", "T_Beam").Glow(1.1f).Flow(new Vector2(0f, -3f)), Hit - 0.05f, 1.1f, 1.7f);
            ColorOverLife(ps, Grad(new[] { Sun, Orange }, new[] { 0f, 1f }, new[] { 0f, 0.05f, 0.5f, 1f }, new[] { 0f, 0.8f, 0.5f, 0f }));
        }

        // the bolt: crooked, jumping between shapes, flickering
        {
            var ps = Hang(root, "bolt", Material(Name, "bolt", "T_Bolts").Glow(2.2f), Hit, 0.85f, 2f);
            Sheet(ps, 2, 2, 10);
            ColorOverLife(ps, Grad(new[] { White, Sun }, new[] { 0f, 0.3f },
                new[] { 0f, 0.1f, 0.2f, 0.35f, 0.5f, 0.7f, 1f }, new[] { 1f, 0.55f, 1f, 0.6f, 1f, 0.8f, 0f }));
        }

        // impact: flash, the fan of spikes, the lens streak, sparkles
        {
            var flash = Layer(root, "flash", Material(Name, "flash", "T_Glow").Glow(3.5f), Hit, 0.05f);
            flash.transform.localPosition = new Vector3(0f, 0.3f, 0f);
            var fm = flash.main;
            fm.startLifetime = 0.25f;
            fm.startSize = 4f;
            Burst(flash, 1);
            SizeOverLife(flash, Curve(1f, 0f, 0.5f, 0.3f, 1f, 1f, 0.9f));
            ColorOverLife(flash, Grad(new[] { White, Sun }, new[] { 0f, 1f }, new[] { 0f, 0.3f, 1f }, new[] { 1f, 0.6f, 0f }));

            var spikes = Layer(root, "spikes", Material(Name, "spikes", "T_Spikes").Glow(1.9f), Hit, 0.05f);
            var sm = spikes.main;
            sm.startLifetime = 0.38f;
            sm.startSize3D = true;
            sm.startSizeX = 6.5f;
            sm.startSizeY = 3.2f;
            sm.startSizeZ = 1f;
            Burst(spikes, 1);
            var sr = spikes.GetComponent<ParticleSystemRenderer>();
            sr.renderMode = ParticleSystemRenderMode.VerticalBillboard;
            sr.pivot = new Vector3(0f, 0.42f, 0f);   // the fan's root at the floor
            var ss = spikes.sizeOverLifetime;
            ss.enabled = true;
            ss.separateAxes = true;
            ss.x = Curve(1f, 0f, 0.4f, 0.3f, 1f, 1f, 1.1f);
            ss.y = Curve(1f, 0f, 0.3f, 0.3f, 1f, 1f, 0.8f);
            ss.z = 1f;
            ColorOverLife(spikes, Grad(new[] { White, Sun }, new[] { 0f, 0.4f }, new[] { 0f, 0.4f, 1f }, new[] { 1f, 0.9f, 0f }));

            var streak = Layer(root, "streak", Material(Name, "streak", "T_Glow").Glow(2.2f), Hit, 0.05f);
            streak.transform.localPosition = new Vector3(0f, 0.45f, 0f);
            var stm = streak.main;
            stm.startLifetime = 0.22f;
            stm.startSize3D = true;
            stm.startSizeX = 9f;
            stm.startSizeY = 0.14f;
            stm.startSizeZ = 1f;
            Burst(streak, 1);
            ColorOverLife(streak, Grad(new[] { White, Sun }, new[] { 0f, 1f }, new[] { 0f, 1f }, new[] { 1f, 0f }));

            var stars = Layer(root, "sparkles", Material(Name, "sparkles", "T_Star").Glow(2.2f), Hit, 0.9f);
            stars.transform.localPosition = new Vector3(0f, 0.9f, 0f);
            var stam = stars.main;
            stam.startLifetime = Range(0.18f, 0.32f);
            stam.startSize = Range(0.4f, 0.9f);
            var sem = stars.emission;
            sem.SetBursts(new[] { new ParticleSystem.Burst(0f, 3) });
            sem.rateOverTime = Curve(10f, 0f, 1f, 1f, 0.2f);
            Sphere(stars, 1.8f);
            SizeOverLife(stars, Curve(1f, 0f, 0.2f, 0.4f, 1f, 1f, 0.3f));
            ColorOverLife(stars, Grad(new[] { White, White }, new[] { 0f, 1f }, new[] { 0f, 0.3f, 1f }, new[] { 0f, 1f, 0f }));
        }

        // the floor: the disc of streaming light and ribbon rings swirling out over it
        {
            var glow = Floor(root, "floorglow", Material(Name, "floorglow", "T_Glow").Glow(1.2f), Hit, 1.2f, 5f, 0.01f);
            SizeOverLife(glow, Curve(1f, 0f, 0.5f, 0.2f, 1f, 1f, 1f));
            ColorOverLife(glow, Grad(new[] { Sun, Orange }, new[] { 0f, 1f }, new[] { 0f, 1f }, new[] { 0.8f, 0f }));

            var disc = Floor(root, "disc", Material(Name, "disc", "T_Flow").Glow(1.5f), Hit, 0.9f, 6.5f, 0.02f);
            var dspin = disc.rotationOverLifetime;
            dspin.enabled = true;
            dspin.z = 0.6f;
            SizeOverLife(disc, Curve(1f, 0f, 0.35f, 0.25f, 0.95f, 1f, 1.05f));
            ColorOverLife(disc, Grad(new[] { White, Sun, Orange }, new[] { 0f, 0.3f, 1f }, new[] { 0f, 0.4f, 1f }, new[] { 1f, 0.8f, 0f }));

            float[] sizes = { 5.5f, 7.5f, 9.5f }, lives = { 0.6f, 0.75f, 0.9f };
            for (int i = 0; i < 3; i++)
            {
                var ring = Floor(root, "ring" + i, Material(Name, "ring" + i, "T_Swirl").Glow(1.3f), Hit + 0.04f * i, lives[i], sizes[i], 0.03f + 0.01f * i);
                var spin = ring.rotationOverLifetime;
                spin.enabled = true;
                spin.z = i % 2 == 0 ? 1.2f : -1.2f;
                SizeOverLife(ring, Curve(1f, 0f, 0.25f, 0.4f, 0.85f, 1f, 1f));
                ColorOverLife(ring, Grad(new[] { White, Sun, Orange }, new[] { 0f, 0.3f, 1f }, new[] { 0f, 0.5f, 1f }, new[] { 1f, 0.8f, 0f }));
            }
        }

        // arcs crawling across the floor, and big ones snapping round the rim
        for (int i = 0; i < 2; i++)
        {
            bool rim = i == 1;
            var ps = Layer(root, rim ? "rimarcs" : "arcs", Material(Name, rim ? "rimarcs" : "arcs", "T_Arc").Glow(2.4f), Hit + (rim ? 0.08f : 0.02f), rim ? 0.45f : 0.75f);
            ps.transform.localPosition = new Vector3(0f, 0.05f, 0f);
            var main = ps.main;
            main.startLifetime = Range(0.05f, 0.12f);
            main.startSize = rim ? Range(1.8f, 2.8f) : Range(0.8f, 1.6f);
            main.startRotation = Range(0f, 2 * Mathf.PI);
            var em = ps.emission;
            em.rateOverTime = rim ? new ParticleSystem.MinMaxCurve(14f) : Curve(45f, 0f, 1f, 1f, 0.2f);
            FloorRing(ps, rim ? 2.8f : 2.2f, rim ? 0f : 1f);
            ps.GetComponent<ParticleSystemRenderer>().renderMode = ParticleSystemRenderMode.HorizontalBillboard;
            ColorOverLife(ps, Grad(new[] { White, Sun }, new[] { 0f, 1f }, new[] { 0f, 0.4f, 1f }, new[] { 1f, 0.6f, 0f }));
        }

        // rocks thrown up, tumbling, bouncing on the floor
        {
            var ps = Layer(root, "rocks", RockMaterial(), Hit, 0.05f);
            ps.transform.localPosition = new Vector3(0f, 0.2f, 0f);
            var main = ps.main;
            main.startSpeed = Range(2.5f, 4.5f);
            main.startLifetime = Range(0.9f, 1.2f);
            main.startSize = Range(0.08f, 0.2f);
            main.startRotation3D = true;
            main.startRotationX = Range(0f, 6.3f);
            main.startRotationY = Range(0f, 6.3f);
            main.startRotationZ = Range(0f, 6.3f);
            main.gravityModifier = 2.8f;
            main.startColor = RockDark;
            Burst(ps, 14);
            Dome(ps, 0.4f);
            var sh = ps.shape;
            sh.rotation = new Vector3(-70f, 0f, 0f);   // the dome tipped away from the camera: nothing thrown into the lens
            var spin = ps.rotationOverLifetime;
            spin.enabled = true;
            spin.separateAxes = true;
            spin.x = Range(-8f, 8f);
            spin.y = Range(-8f, 8f);
            spin.z = Range(-8f, 8f);
            FloorCollision(ps, root, 0.3f, 0.5f);
            var r = ps.GetComponent<ParticleSystemRenderer>();
            r.renderMode = ParticleSystemRenderMode.Mesh;
            r.SetMeshes(new[] { Rock(Name, 1), Rock(Name, 2), Rock(Name, 3) });
            // URP's particle shader reads the standard streams: VFX Essential's layout (Layer) garbles the meshes
            r.SetActiveVertexStreams(new System.Collections.Generic.List<ParticleSystemVertexStream> {
                ParticleSystemVertexStream.Position, ParticleSystemVertexStream.Normal,
                ParticleSystemVertexStream.Color, ParticleSystemVertexStream.UV });
            r.enableGPUInstancing = false;
            ColorOverLife(ps, Grad(new[] { White, White }, new[] { 0f, 1f }, new[] { 0f, 0.8f, 1f }, new[] { 1f, 1f, 0f }));
        }

        // the aftermath on the floor: a scorch splat, the cracks glowing and cooling
        {
            var scorch = Floor(root, "scorch", Material(Name, "scorch", "T_Scorch").Blended(), Hit + 0.06f, 2.8f, 4.6f, 0.005f);
            SizeOverLife(scorch, Curve(1f, 0f, 0.7f, 0.08f, 1f, 1f, 1f));
            ColorOverLife(scorch, Grad(new[] { ScorchDark, ScorchDark }, new[] { 0f, 1f }, new[] { 0f, 0.06f, 0.7f, 1f }, new[] { 0f, 0.85f, 0.75f, 0f }));

            var cracks = Floor(root, "cracks", Material(Name, "cracks", "T_Web").Glow(1.7f), Hit + 0.12f, 2.6f, 3.1f, 0.015f);
            ColorOverLife(cracks, Grad(new[] { Sun, Orange, Ember }, new[] { 0f, 0.3f, 1f }, new[] { 0f, 0.05f, 0.6f, 1f }, new[] { 0f, 1f, 0.9f, 0f }));
        }

        // dust: puffs that settle round the rim and drift, never thrown
        for (int i = 0; i < 2; i++)
        {
            var m = Material(Name, "dust" + i, i == 0 ? "T_Smoke01" : "T_Smoke02").Blended().Clamp1()
                .Distort("T_Noise", 0.025f, new Vector2(0.02f, 0.08f));
            var ps = Layer(root, "dust" + i, m, Hit + 0.06f + 0.25f * i, 0.35f);
            ps.transform.localPosition = new Vector3(0f, 0.3f, 0f);
            var main = ps.main;
            main.startSpeed = Range(0.25f, 0.7f);
            main.startLifetime = Range(1.8f, 2.5f);
            main.startSize = Range(1f, 1.6f);
            main.startRotation = Range(0f, 2 * Mathf.PI);
            main.gravityModifier = -0.03f;
            var em = ps.emission;
            em.rateOverTime = i == 0 ? 22f : 12f;
            FloorRing(ps, i == 0 ? 2f : 2.5f, 0.35f);
            SizeOverLife(ps, Curve(1f, 0f, 0.75f, 1f, 1.35f));
            var rot = ps.rotationOverLifetime;
            rot.enabled = true;
            rot.z = Range(-0.25f, 0.25f);
            ColorOverLife(ps, Grad(new[] { DustLit, Dust }, new[] { 0f, 0.5f }, new[] { 0f, 0.2f, 0.6f, 1f }, new[] { 0f, 0.5f, 0.38f, 0f }));   // a few soft puffs, not a wall
        }

        // embers rising off the strike
        {
            var ps = Layer(root, "embers", Material(Name, "embers", "T_Glow").Glow(2.4f), Hit + 0.05f, 1.4f);
            ps.transform.localPosition = new Vector3(0f, 0.3f, 0f);
            var main = ps.main;
            main.startLifetime = Range(0.6f, 1.1f);
            main.startSize = Range(0.03f, 0.07f);
            main.startColor = new ParticleSystem.MinMaxGradient(Sun, Orange);
            var em = ps.emission;
            em.rateOverTime = Curve(40f, 0f, 1f, 1f, 0.2f);
            Sphere(ps, 1.3f);
            var vel = ps.velocityOverLifetime;
            vel.enabled = true;
            vel.space = ParticleSystemSimulationSpace.Local;
            vel.x = Range(-0.3f, 0.3f);
            vel.y = Range(1f, 2.4f);
            vel.z = Range(-0.3f, 0.3f);
            var n = ps.noise;
            n.enabled = true;
            n.strength = 0.4f;
            n.frequency = 1f;
            var r = ps.GetComponent<ParticleSystemRenderer>();
            r.renderMode = ParticleSystemRenderMode.Stretch;
            r.velocityScale = 0.08f;
            r.lengthScale = 1f;
            ColorOverLife(ps, Grad(new[] { White, White }, new[] { 0f, 1f }, new[] { 0f, 0.15f, 0.7f, 1f }, new[] { 0f, 1f, 1f, 0f }));
        }
        return root.gameObject;
    }
}
