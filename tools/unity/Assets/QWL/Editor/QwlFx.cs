// Building blocks for effects: VFX Essential materials set up from code (a
// float and its keyword together, as the shader's AGENTS.md asks), and
// Shuriken systems with every default an effect shouldn't inherit undone.
using System.Collections.Generic;
using UnityEditor;
using UnityEngine;

public static class QwlFx
{
    public static readonly Color White = Color.white;
    public static readonly Color Gold = Hex(0xf5b400);     // QWL_HEX_TIER_GOLD
    public static readonly Color Accent = Hex(0xff3b1f);   // QWL_HEX_ACCENT
    public static readonly Color Deep = Hex(0xc92a14);     // QWL_HEX_ACCENT_DEEP
    public static readonly Color Ember = Hex(0xff7a2a);
    public static readonly Color Amber = Hex(0xff8a1f);    // gold's hue, kept when it's bright (gold clips to yellow)

    public static Color Hex(int rgb, float a = 1f)
    {
        return new Color(((rgb >> 16) & 255) / 255f, ((rgb >> 8) & 255) / 255f, (rgb & 255) / 255f, a);
    }

    // ------------------------------------------------------------ materials

    public class Mat
    {
        public readonly Material m;
        public Mat(Material m) { this.m = m; }

        public Mat Toggle(string prop, string keyword, bool on)
        {
            m.SetFloat(prop, on ? 1f : 0f);
            if (on) m.EnableKeyword(keyword); else m.DisableKeyword(keyword);
            return this;
        }

        // A KeywordEnum: the float, its keyword on, the group's others off.
        public Mat Enum(string prop, string prefix, string[] values, int pick)
        {
            m.SetFloat(prop, pick);
            for (int i = 0; i < values.Length; i++)
            {
                string k = prefix + values[i];
                if (i == pick) m.EnableKeyword(k); else m.DisableKeyword(k);
            }
            return this;
        }

        public Mat F(string prop, float v) { m.SetFloat(prop, v); return this; }
        public Mat V(string prop, Vector4 v) { m.SetVector(prop, v); return this; }
        public Mat C(string prop, Color c) { m.SetColor(prop, c); return this; }
        public Mat T(string prop, string tex) { m.SetTexture(prop, QwlVfxSetup.Tex(tex)); return this; }

        // Light, added: everything here glows.
        public Mat Additive() { return F("_DstBlendMode", 1f); }

        // Matter, blended: smoke and dust, which cover. Drawn before the light (queue).
        public Mat Blended() { m.renderQueue = 2990; return F("_DstBlendMode", 10f); }

        public Mat Glow(float scaler) { return F("_EmissionScaler", scaler); }

        public Mat Clamp1() { return F("_Diff1WrapOn", 1f).F("_Diff1WrapMode", 2f); }

        // Diffuse clamped across, tiling along V, scrolling at `speed` UV / s: a beam's streaks flowing.
        public Mat Flow(Vector2 speed)
        {
            return F("_Diff1WrapOn", 1f).F("_Diff1WrapMode", 5f).F("_Diff1WrapModeU", 2f).F("_Diff1WrapModeV", 1f)
                .V("_DiffuseTex1Speed", speed);
        }

        // Particle Custom Data feeds the material (CD2.x dissolve range ...).
        public Mat CustomData() { return Toggle("_UseCustomData", "_USECUSTOMDATA_ON", true); }

        // Burns away along `tex` (dissolve range from CD2.x), an edge of `edge` (HDR) on the burning line.
        public Mat Dissolve(string tex, float smooth, float edgeWidth, Color edge)
        {
            Toggle("_DissolveOn", "_DISSOLVEON_ON", true);
            Enum("_DissolveBlendType", "_DISSOLVEBLENDTYPE_", new[] { "ADD", "MULTIPLY", "TINT", "SELECT" }, 0);
            T("_DissolveTex", tex).F("_DissolveTexChannel", 0f);
            F("_DissolveRangeCustom2x", 0f).F("_SmoothIntensityCustom2y", smooth);
            F("_DissolveEdgeRange", edgeWidth).C("_DissolveEdgeColor", edge);
            // each particle reads the dissolve map at its own spot (CD1.z, CD1.w)
            F("_DissTexOffsetXCoord", 3f).F("_DissTexOffsetYCoord", 4f).F("_MaskOffsetXCoord", 0f).F("_MaskOffsetYCoord", 0f);
            return this;
        }

        // UVs pushed about by a scrolling noise: heat, licks.
        public Mat Distort(string tex, float strength, Vector2 speed)
        {
            Toggle("_NoiseTexOn", "_NOISETEXON_ON", true);
            T("_NoiseTex", tex).F("_NoiseTexChannel", 0f);
            F("_NoiseIntensityCustom2z", strength).V("_NoiseSpeed", speed);
            return this;
        }
    }

    public static Mat Material(string effect, string layer, string diffuse)
    {
        var shader = Shader.Find("VFX/Essential");
        if (shader == null) throw new System.Exception("qwl: shader VFX/Essential not found");
        string path = QwlVfxSetup.Root + "/Materials/" + effect + "_" + layer + ".mat";
        AssetDatabase.DeleteAsset(path);
        var m = new Material(shader) { name = effect + "_" + layer };
        AssetDatabase.CreateAsset(m, path);
        m.renderQueue = 3000;
        return new Mat(m).T("_DiffuseTex1", diffuse).Additive();
    }

    // ------------------------------------------------------------ particles

    // A system that does nothing until told: no loop, no emission, no shape
    // spread, local space; its renderer feeds VFX Essential every stream it reads.
    public static ParticleSystem Layer(Transform parent, string name, Mat mat, float delay, float duration)
    {
        var go = new GameObject(name);
        go.transform.SetParent(parent, false);
        var ps = go.AddComponent<ParticleSystem>();
        ps.Stop(true, ParticleSystemStopBehavior.StopEmittingAndClear);
        var main = ps.main;
        main.playOnAwake = true;
        main.loop = false;
        main.duration = duration;
        main.startDelay = delay;
        main.startSpeed = 0f;
        main.startLifetime = 1f;
        main.startSize = 1f;
        main.startRotation = 0f;
        main.simulationSpace = ParticleSystemSimulationSpace.Local;
        main.scalingMode = ParticleSystemScalingMode.Hierarchy;
        main.maxParticles = 500;
        var em = ps.emission;
        em.rateOverTime = 0f;
        var sh = ps.shape;
        sh.enabled = false;

        var r = go.GetComponent<ParticleSystemRenderer>();
        r.sharedMaterial = mat.m;
        r.renderMode = ParticleSystemRenderMode.Billboard;
        r.sortMode = ParticleSystemSortMode.OldestInFront;
        r.maxParticleSize = 10f;   // the default clamps a particle to half the screen: floor decals and flashes stop growing
        r.SetActiveVertexStreams(new List<ParticleSystemVertexStream> {
            ParticleSystemVertexStream.Position, ParticleSystemVertexStream.Normal, ParticleSystemVertexStream.Color,
            ParticleSystemVertexStream.UV, ParticleSystemVertexStream.UV2,
            ParticleSystemVertexStream.Custom1XYZW, ParticleSystemVertexStream.Custom2XYZW });
        return ps;
    }

    public static void Burst(ParticleSystem ps, int count)
    {
        ps.emission.SetBursts(new[] { new ParticleSystem.Burst(0f, (short)count) });
    }

    public static ParticleSystem.MinMaxCurve Range(float a, float b) { return new ParticleSystem.MinMaxCurve(a, b); }

    public static ParticleSystem.MinMaxCurve Curve(float scale, params float[] tv)
    {
        var keys = new Keyframe[tv.Length / 2];
        for (int i = 0; i < keys.Length; i++) keys[i] = new Keyframe(tv[2 * i], tv[2 * i + 1]);
        var c = new AnimationCurve(keys);
        for (int i = 0; i < keys.Length; i++) c.SmoothTangents(i, 0f);
        return new ParticleSystem.MinMaxCurve(scale, c);
    }

    // (t, colour) keys and (t, alpha) keys
    public static Gradient Grad(Color[] cols, float[] ct, float[] at, float[] av)
    {
        var g = new Gradient();
        var ck = new GradientColorKey[cols.Length];
        for (int i = 0; i < cols.Length; i++) ck[i] = new GradientColorKey(cols[i], ct[i]);
        var ak = new GradientAlphaKey[at.Length];
        for (int i = 0; i < at.Length; i++) ak[i] = new GradientAlphaKey(av[i], at[i]);
        g.SetKeys(ck, ak);
        return g;
    }

    public static void ColorOverLife(ParticleSystem ps, Gradient g)
    {
        var col = ps.colorOverLifetime;
        col.enabled = true;
        col.color = new ParticleSystem.MinMaxGradient(g);
    }

    public static void SizeOverLife(ParticleSystem ps, ParticleSystem.MinMaxCurve c)
    {
        var s = ps.sizeOverLifetime;
        s.enabled = true;
        s.size = c;
    }

    // CD2.x (dissolve range) over each particle's life, and CD1.zw: a random
    // spot on the dissolve map, so no two burn alike.
    public static void DissolveOverLife(ParticleSystem ps, ParticleSystem.MinMaxCurve range)
    {
        var cd = ps.customData;
        cd.enabled = true;
        cd.SetMode(ParticleSystemCustomData.Custom1, ParticleSystemCustomDataMode.Vector);
        cd.SetVectorComponentCount(ParticleSystemCustomData.Custom1, 4);
        cd.SetVector(ParticleSystemCustomData.Custom1, 0, 0f);
        cd.SetVector(ParticleSystemCustomData.Custom1, 1, 0f);
        cd.SetVector(ParticleSystemCustomData.Custom1, 2, Range(0f, 1f));
        cd.SetVector(ParticleSystemCustomData.Custom1, 3, Range(0f, 1f));
        cd.SetMode(ParticleSystemCustomData.Custom2, ParticleSystemCustomDataMode.Vector);
        cd.SetVectorComponentCount(ParticleSystemCustomData.Custom2, 4);
        cd.SetVector(ParticleSystemCustomData.Custom2, 0, range);
        cd.SetVector(ParticleSystemCustomData.Custom2, 1, 0f);
        cd.SetVector(ParticleSystemCustomData.Custom2, 2, 0f);
        cd.SetVector(ParticleSystemCustomData.Custom2, 3, 0f);
    }

    // The texture is a cols x rows sheet: each particle starts on a random cell (or the first) and
    // steps through them `cycles` times over its life (a bolt flickering between shapes).
    public static void Sheet(ParticleSystem ps, int cols, int rows, float cycles, bool randomStart = true)
    {
        var ts = ps.textureSheetAnimation;
        ts.enabled = true;
        ts.mode = ParticleSystemAnimationMode.Grid;
        ts.numTilesX = cols;
        ts.numTilesY = rows;
        ts.animation = ParticleSystemAnimationType.WholeSheet;
        ts.frameOverTime = Curve(1f, 0f, 0f, 1f, 1f);
        // layers drawing the same shapes (a strike's core and rim) start together instead
        ts.startFrame = randomStart ? Range(0f, cols * rows) : new ParticleSystem.MinMaxCurve(0f);
        ts.cycleCount = Mathf.Max(1, Mathf.RoundToInt(cycles));
    }

    // A low-poly rock: an icosahedron with its corners pushed in and out, flat-faced
    // (each face its own vertices). Saved under Effects/ so prefabs keep it.
    public static Mesh Rock(string effect, int seed)
    {
        string path = QwlVfxSetup.Root + "/Effects/" + effect + "_rock" + seed + ".asset";
        AssetDatabase.DeleteAsset(path);
        var rnd = new System.Random(seed);
        float t = (1f + Mathf.Sqrt(5f)) / 2f;
        var c = new[] {
            new Vector3(-1, t, 0), new Vector3(1, t, 0), new Vector3(-1, -t, 0), new Vector3(1, -t, 0),
            new Vector3(0, -1, t), new Vector3(0, 1, t), new Vector3(0, -1, -t), new Vector3(0, 1, -t),
            new Vector3(t, 0, -1), new Vector3(t, 0, 1), new Vector3(-t, 0, -1), new Vector3(-t, 0, 1) };
        for (int i = 0; i < c.Length; i++)
            c[i] = c[i].normalized * (0.65f + 0.35f * (float)rnd.NextDouble()) * new Vector3(1f, 0.75f, 1f).magnitude / 1.4f;
        int[] f = { 0,11,5, 0,5,1, 0,1,7, 0,7,10, 0,10,11, 1,5,9, 5,11,4, 11,10,2, 10,7,6, 7,1,8,
                    3,9,4, 3,4,2, 3,2,6, 3,6,8, 3,8,9, 4,9,5, 2,4,11, 6,2,10, 8,6,7, 9,8,1 };
        var v = new Vector3[f.Length];
        var uv = new Vector2[f.Length];
        var tri = new int[f.Length];
        for (int i = 0; i < f.Length; i++)
        {
            v[i] = c[f[i]];
            uv[i] = new Vector2((i % 3) * 0.5f, (i % 3 == 2) ? 1f : 0f);
            tri[i] = i;
        }
        var mesh = new Mesh { name = effect + "_rock" + seed, vertices = v, uv = uv, triangles = tri };
        mesh.RecalculateNormals();
        mesh.RecalculateBounds();
        AssetDatabase.CreateAsset(mesh, path);
        return mesh;
    }

    // Particles bounce off the floor (y = 0 under `root`), losing most of their speed.
    public static void FloorCollision(ParticleSystem ps, Transform root, float bounce, float dampen)
    {
        var floor = root.Find("floor");
        if (floor == null)
        {
            floor = new GameObject("floor").transform;
            floor.SetParent(root, false);
        }
        var col = ps.collision;
        col.enabled = true;
        col.type = ParticleSystemCollisionType.Planes;
        col.SetPlane(0, floor);
        col.bounce = bounce;
        col.dampen = dampen;
        col.lifetimeLoss = 0f;
    }

    public static void Drag(ParticleSystem ps, float drag)
    {
        var lv = ps.limitVelocityOverLifetime;
        lv.enabled = true;
        lv.limit = 1000f;
        lv.drag = drag;
        lv.multiplyDragByParticleSize = false;
        lv.multiplyDragByParticleVelocity = false;
    }

    public static void Circle(ParticleSystem ps, float radius, float thickness)
    {
        var sh = ps.shape;
        sh.enabled = true;
        sh.shapeType = ParticleSystemShapeType.Circle;
        sh.radius = radius;
        sh.radiusThickness = thickness;   // 0: from the edge, 1: anywhere inside
        sh.arcMode = ParticleSystemShapeMultiModeValue.Random;
    }

    // Ground view (Y up): a dome over the floor, particles flying out and up.
    public static void Dome(ParticleSystem ps, float radius)
    {
        var sh = ps.shape;
        sh.enabled = true;
        sh.shapeType = ParticleSystemShapeType.Hemisphere;
        sh.radius = radius;
        sh.radiusThickness = 1f;
        sh.rotation = new Vector3(-90f, 0f, 0f);   // the hemisphere's pole from +Z to +Y
    }

    // Ground view: a ring on the floor, particles running out along it.
    public static void FloorRing(ParticleSystem ps, float radius, float thickness)
    {
        Circle(ps, radius, thickness);
        var sh = ps.shape;
        sh.rotation = new Vector3(90f, 0f, 0f);    // the circle from the XY plane onto XZ
    }

    public static void Sphere(ParticleSystem ps, float radius)
    {
        var sh = ps.shape;
        sh.enabled = true;
        sh.shapeType = ParticleSystemShapeType.Sphere;
        sh.radius = radius;
        sh.radiusThickness = 1f;
    }
}
