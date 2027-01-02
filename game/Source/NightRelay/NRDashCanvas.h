#pragma once
#include "CoreMinimal.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/HUD.h"
#include "RenderResource.h"
#include "NRDashLayout.h"
#include "NRSlateHUD.h"

namespace NRDash {
using Tone = FLinearColor;

// Unified "Nocturnal Frosted Glass + Tactical Hairline Grid" palette (90-8-2 rule).
inline const Tone Ink(.035f, .048f, .078f, .88f);
inline const Tone Obsidian(.028f, .038f, .064f, .88f);
inline const Tone White(.955f, .968f, .990f, 1.f);
inline const Tone Muted(.645f, .700f, .785f, 1.f);
inline const Tone Aqua(.290f, .871f, .871f, 1.f);      // Tactical Ice Teal
inline const Tone Rose(1.00f, .302f, .369f, 1.f);      // Signal Coral
inline const Tone Safe(.227f, .839f, .620f, 1.f);      // Protected Mint
inline const Tone Danger(1.00f, .302f, .369f, 1.f);    // Signal Coral
inline const Tone Lilac(.640f, .480f, .980f, 1.f);     // Soft Violet
inline const Tone Gold(.941f, .761f, .294f, 1.f);      // Champagne Gold
inline const Tone Black(.040f, .050f, .072f, .96f);
inline const Tone Glass(.045f, .060f, .096f, .78f);
inline const Tone Card(.038f, .052f, .086f, .84f);
inline const Tone CardRaised(.072f, .095f, .148f, .90f);
inline const Tone Border(1.0f, 1.0f, 1.0f, .11f);
inline const Tone BorderBright(1.0f, 1.0f, 1.0f, .24f);
inline const Tone KeyBg(.105f, .135f, .200f, .94f);
inline const Tone Glow(.0f, .0f, .0f, .38f);

struct Paint {
    AHUD& hud;
    UCanvas* canvas;
    Layout layout;
    float s, w, h;
    bool bSlate;

    Paint(AHUD& in, UCanvas* surface)
        : hud(in), canvas(surface), layout(surface->ClipX, surface->ClipY),
          s(float(layout.s)), w(float(layout.w)), h(float(layout.h)),
          bSlate(NRSlateHUD::IsActive()) {}

    void drawTris(TArray<FCanvasUVTri>& tris) const {
        if (!canvas || tris.Num() == 0) return;
        const FCanvasTileItem whiteTile(FVector2D::ZeroVector, FVector2D(1., 1.), FLinearColor::White);
        FCanvasTriangleItem item(tris, whiteTile.Texture);
        item.BlendMode = SE_BLEND_Translucent;
        canvas->DrawItem(item);
    }

    void box(float x, float y, float width, float height, Tone color) const {
        if (width <= 0.f || height <= 0.f || color.A <= 0.001f) return;
        if (bSlate) {
            NRSlateHUD::AddBox(x * s, y * s, width * s, height * s, color);
            return;
        }
        if (!canvas) return;
        const float x0 = FMath::RoundToFloat(x * s);
        const float y0 = FMath::RoundToFloat(y * s);
        FCanvasTileItem item(FVector2D(x0, y0), FVector2D(FMath::Max(1.f, FMath::RoundToFloat((x + width) * s) - x0), FMath::Max(1.f, FMath::RoundToFloat((y + height) * s) - y0)), color);
        item.BlendMode = SE_BLEND_Translucent;
        canvas->DrawItem(item);
    }

    void line(float x, float y, float ex, float ey, Tone color, float size = 1.f) const {
        if (color.A <= 0.001f) return;
        if (bSlate) {
            NRSlateHUD::AddLine(x * s, y * s, ex * s, ey * s, color, size * s);
            return;
        }
        if (!canvas) return;
        const FVector2D a(x * s, y * s);
        const FVector2D b(ex * s, ey * s);
        const FVector2D d = b - a;
        const float len = float(d.Size());
        if (len < 0.05f) return;
        const float half = FMath::Max(0.45f, size * s * 0.5f);
        const FVector2D n(-d.Y / len * half, d.X / len * half);
        TArray<FCanvasUVTri> tris;
        tris.Reserve(2);
        FCanvasUVTri t0{}, t1{};
        t0.V0_Pos = a + n; t0.V1_Pos = b + n; t0.V2_Pos = b - n;
        t0.V0_Color = t0.V1_Color = t0.V2_Color = color;
        t1.V0_Pos = a + n; t1.V1_Pos = b - n; t1.V2_Pos = a - n;
        t1.V0_Color = t1.V1_Color = t1.V2_Color = color;
        tris.Add(t0);
        tris.Add(t1);
        drawTris(tris);
    }

    void poly(const TArray<FVector2D>& pts, Tone tone) const {
        if (pts.Num() < 3 || tone.A <= 0.001f) return;
        if (bSlate) {
            TArray<NRSlateHUD::FVert> verts;
            TArray<uint32> idxs;
            verts.Reserve(pts.Num());
            idxs.Reserve((pts.Num() - 2) * 3);
            for (const FVector2D& p : pts) {
                verts.Add({FVector2f(float(p.X) * s, float(p.Y) * s), tone});
            }
            for (int32 i = 2; i < pts.Num(); ++i) {
                idxs.Add(0);
                idxs.Add(uint32(i - 1));
                idxs.Add(uint32(i));
            }
            NRSlateHUD::AddTriangles(verts, idxs);
            return;
        }
        if (!canvas) return;
        TArray<FCanvasUVTri> tris;
        tris.Reserve(pts.Num() - 2);
        for (int32 i = 2; i < pts.Num(); ++i) {
            FCanvasUVTri t{};
            t.V0_Pos = pts[0] * s;
            t.V1_Pos = pts[i - 1] * s;
            t.V2_Pos = pts[i] * s;
            t.V0_Color = t.V1_Color = t.V2_Color = tone;
            tris.Add(t);
        }
        drawTris(tris);
    }

    void quad(FVector2D p0, FVector2D p1, FVector2D p2, FVector2D p3,
              Tone c0, Tone c1, Tone c2, Tone c3) const {
        if (c0.A <= 0.001f && c1.A <= 0.001f && c2.A <= 0.001f && c3.A <= 0.001f) return;
        if (bSlate) {
            TArray<NRSlateHUD::FVert> verts;
            verts.Reserve(4);
            verts.Add({FVector2f(float(p0.X) * s, float(p0.Y) * s), c0});
            verts.Add({FVector2f(float(p1.X) * s, float(p1.Y) * s), c1});
            verts.Add({FVector2f(float(p2.X) * s, float(p2.Y) * s), c2});
            verts.Add({FVector2f(float(p3.X) * s, float(p3.Y) * s), c3});
            const TArray<uint32> idxs = {0, 1, 2, 0, 2, 3};
            NRSlateHUD::AddTriangles(verts, idxs);
            return;
        }
        if (!canvas) return;
        TArray<FCanvasUVTri> tris;
        tris.Reserve(2);
        FCanvasUVTri t0{}, t1{};
        t0.V0_Pos = p0 * s; t0.V1_Pos = p1 * s; t0.V2_Pos = p2 * s;
        t0.V0_Color = c0;   t0.V1_Color = c1;   t0.V2_Color = c2;
        t1.V0_Pos = p0 * s; t1.V1_Pos = p2 * s; t1.V2_Pos = p3 * s;
        t1.V0_Color = c0;   t1.V1_Color = c2;   t1.V2_Color = c3;
        tris.Add(t0);
        tris.Add(t1);
        drawTris(tris);
    }

    void vgrad(float x, float y, float width, float height, Tone topColor, Tone bottomColor) const {
        if (width <= 0.f || height <= 0.f) return;
        quad({x, y}, {x + width, y}, {x + width, y + height}, {x, y + height},
             topColor, topColor, bottomColor, bottomColor);
    }

    void hgrad(float x, float y, float width, float height, Tone leftColor, Tone rightColor) const {
        if (width <= 0.f || height <= 0.f) return;
        quad({x, y}, {x + width, y}, {x + width, y + height}, {x, y + height},
             leftColor, rightColor, rightColor, leftColor);
    }

    // Smooth GPU SDF rounded rectangle under Slate; high-segment fallback under UCanvas.
    void rrect(float x, float y, float width, float height, float radius, Tone color, int32 segs = 12) const {
        if (width <= 0.f || height <= 0.f || color.A <= 0.001f) return;
        const float r = FMath::Clamp(radius, 0.f, FMath::Min(width, height) * .5f);
        if (bSlate) {
            NRSlateHUD::AddRoundedBox(x * s, y * s, width * s, height * s, r * s, color, FLinearColor::Transparent, 0.f);
            return;
        }
        if (r < .6f) { box(x, y, width, height, color); return; }
        const int32 n = FMath::Clamp(segs, 6, 16);
        TArray<FVector2D> pts;
        pts.Reserve((n + 1) * 4);
        const float cx[4] = {x + width - r, x + width - r, x + r, x + r};
        const float cy[4] = {y + r, y + height - r, y + height - r, y + r};
        const float a0[4] = {-HALF_PI, 0.f, HALF_PI, PI};
        for (int32 c = 0; c < 4; ++c) {
            for (int32 i = 0; i <= n; ++i) {
                const float a = a0[c] + (HALF_PI * i) / float(n);
                pts.Emplace(cx[c] + FMath::Cos(a) * r, cy[c] + FMath::Sin(a) * r);
            }
        }
        poly(pts, color);
    }

    // Smooth GPU SDF rounded border stroke under Slate; batched fallback under UCanvas.
    void rframe(float x, float y, float width, float height, float radius, Tone color, float thick = 1.f, int32 segs = 12) const {
        if (width <= 0.f || height <= 0.f || color.A <= 0.001f) return;
        const float r = FMath::Clamp(radius, 0.f, FMath::Min(width, height) * .5f);
        if (bSlate) {
            NRSlateHUD::AddRoundedBox(x * s, y * s, width * s, height * s, r * s, FLinearColor::Transparent, color, thick * s);
            return;
        }
        if (!canvas) return;
        const int32 n = FMath::Clamp(segs, 6, 16);
        TArray<FVector2D> pts;
        pts.Reserve((n + 1) * 4);
        const float cx[4] = {x + width - r, x + width - r, x + r, x + r};
        const float cy[4] = {y + r, y + height - r, y + height - r, y + r};
        const float a0[4] = {-HALF_PI, 0.f, HALF_PI, PI};
        for (int32 c = 0; c < 4; ++c) {
            for (int32 i = 0; i <= n; ++i) {
                const float a = a0[c] + (HALF_PI * i) / float(n);
                pts.Emplace(cx[c] + FMath::Cos(a) * r, cy[c] + FMath::Sin(a) * r);
            }
        }
        const int32 count = pts.Num();
        const float half = FMath::Max(0.45f, thick * s * 0.5f);
        TArray<FCanvasUVTri> tris;
        tris.Reserve(count * 2);
        for (int32 i = 0; i < count; ++i) {
            const FVector2D a = pts[i] * s;
            const FVector2D b = pts[(i + 1) % count] * s;
            const FVector2D d = b - a;
            const float len = float(d.Size());
            if (len < 0.05f) continue;
            const FVector2D nm(-d.Y / len * half, d.X / len * half);
            FCanvasUVTri t0{}, t1{};
            t0.V0_Pos = a + nm; t0.V1_Pos = b + nm; t0.V2_Pos = b - nm;
            t0.V0_Color = t0.V1_Color = t0.V2_Color = color;
            t1.V0_Pos = a + nm; t1.V1_Pos = b - nm; t1.V2_Pos = a - nm;
            t1.V0_Color = t1.V1_Color = t1.V2_Color = color;
            tris.Add(t0);
            tris.Add(t1);
        }
        drawTris(tris);
    }

    // Batched circular ring polyline (antialiased single draw call under Slate).
    void ring(float cx, float cy, float radius, Tone color, float thick = 1.2f, int32 segs = 64) const {
        if (radius <= 0.f || color.A <= 0.001f) return;
        const int32 n = FMath::Clamp(segs, 16, 128);
        if (bSlate) {
            TArray<FVector2f> pts;
            pts.Reserve(n + 1);
            for (int32 i = 0; i <= n; ++i) {
                const float a = (UE_TWO_PI * i) / float(n);
                pts.Emplace((cx + radius * FMath::Cos(a)) * s, (cy + radius * FMath::Sin(a)) * s);
            }
            NRSlateHUD::AddPolyLine(pts, color, thick * s);
            return;
        }
        for (int32 i = 0; i < n; ++i) {
            const float a = (UE_TWO_PI * i) / float(n);
            const float b = (UE_TWO_PI * (i + 1)) / float(n);
            line(cx + radius * FMath::Cos(a), cy + radius * FMath::Sin(a),
                 cx + radius * FMath::Cos(b), cy + radius * FMath::Sin(b), color, thick);
        }
    }

    // Single-batch annular sector wedge (0 rad = up, clockwise). Eliminates seams and draw-call overhead.
    void arcRing(float cx, float cy, float innerR, float outerR, float startRad, float endRad,
                 Tone color, int32 segs = 32) const {
        if (outerR <= innerR || color.A <= 0.001f) return;
        const int32 n = FMath::Clamp(segs, 4, 64);
        if (bSlate) {
            TArray<NRSlateHUD::FVert> verts;
            TArray<uint32> idxs;
            verts.Reserve((n + 1) * 2);
            idxs.Reserve(n * 6);
            for (int32 i = 0; i <= n; ++i) {
                const float t = float(i) / float(n);
                const float a = FMath::Lerp(startRad, endRad, t);
                const float sn = FMath::Sin(a), cs = FMath::Cos(a);
                verts.Add({FVector2f((cx + innerR * sn) * s, (cy - innerR * cs) * s), color});
                verts.Add({FVector2f((cx + outerR * sn) * s, (cy - outerR * cs) * s), color});
            }
            for (int32 i = 0; i < n; ++i) {
                const uint32 k = uint32(i * 2);
                idxs.Add(k);     idxs.Add(k + 1); idxs.Add(k + 3);
                idxs.Add(k);     idxs.Add(k + 3); idxs.Add(k + 2);
            }
            NRSlateHUD::AddTriangles(verts, idxs);
            return;
        }
        for (int32 i = 0; i < n; ++i) {
            const float a = FMath::Lerp(startRad, endRad, float(i) / float(n));
            const float b = FMath::Lerp(startRad, endRad, float(i + 1) / float(n));
            poly({{cx + innerR * FMath::Sin(a), cy - innerR * FMath::Cos(a)},
                  {cx + outerR * FMath::Sin(a), cy - outerR * FMath::Cos(a)},
                  {cx + outerR * FMath::Sin(b), cy - outerR * FMath::Cos(b)},
                  {cx + innerR * FMath::Sin(b), cy - innerR * FMath::Cos(b)}}, color);
        }
    }

    void tag(float x, float y, float width, float height, Tone color) const {
        const float r = FMath::Clamp(FMath::Min(width, height) * .20f, 3.f, 7.f);
        rrect(x, y, width, height, r, color, 10);
    }

    // Frosted obsidian glass card with subtle drop shadow & crisp top hairline sheen.
    void card(float x, float y, float width, float height, float radius = 10.f,
              Tone fill = Card, Tone borderColor = Border, bool sheen = true) const {
        if (bSlate) {
            if (sheen && height >= 20.f) {
                NRSlateHUD::AddRoundedBox(x * s, (y + 3.f) * s, width * s, height * s, radius * s,
                    Tone(0.f, 0.f, 0.f, 0.28f), FLinearColor::Transparent, 0.f);
            }
            NRSlateHUD::AddRoundedBox(x * s, y * s, width * s, height * s, radius * s, fill, borderColor, 1.0f * s);
            if (sheen && height >= 18.f) {
                const float pad = FMath::Min(radius, width * .15f);
                line(x + pad, y + 1.f, x + width - pad, y + 1.f, Tone(1.f, 1.f, 1.f, .12f), 1.f);
            }
            return;
        }
        rrect(x, y, width, height, radius, fill, 10);
        if (sheen && height >= 18.f) {
            const float pad = FMath::Min(radius, width * .15f);
            vgrad(x + pad, y + 1.f, width - pad * 2.f, FMath::Min(height * .32f, 16.f),
                  Tone(1.f, 1.f, 1.f, .05f), Tone(1.f, 1.f, 1.f, 0.f));
        }
        rframe(x, y, width, height, radius, borderColor, 1.f, 10);
    }

    void accentBar(float x, float y, float height, Tone topColor, Tone bottomColor, float width = 3.f) const {
        if (height <= 2.f) return;
        vgrad(x, y, width, height, topColor, bottomColor);
    }

    UFont* fontForHeight(float height) const {
        if (!GEngine) return nullptr;
        return height >= 19.f ? GEngine->GetLargeFont() : GEngine->GetMediumFont();
    }

    float measureWidth(const FString& text, float height, bool bBold = false) const {
        if (text.IsEmpty()) return 0.f;
        if (bSlate) {
            return NRSlateHUD::MeasureWidth(text, height * s, bBold) / FMath::Max(0.01f, s);
        }
        UFont* face = fontForHeight(height);
        if (!face) return 0.f;
        float tw = 0.f, th = 0.f;
        hud.GetTextSize(text, tw, th, face, 1.f);
        return th > 0.f ? (tw * height / th) : 0.f;
    }

    // Crisp FreeType vector font rendering with true Regular/Bold weight under Slate.
    void label(const FString& text, float x, float cy, float height, Tone color,
               float align = 0.f, float limit = 0.f, bool shade = true, bool bBold = false) const {
        if (text.IsEmpty()) return;
        if (bSlate) {
            NRSlateHUD::AddText(text, x * s, cy * s, height * s, color, align, limit * s, shade, bBold);
            return;
        }
        if (!canvas) return;
        UFont* face = fontForHeight(height);
        if (!face) return;
        float tw = 0.f, th = 0.f;
        hud.GetTextSize(text, tw, th, face, 1.f);
        if (th <= 0.f || tw <= 0.f) return;
        float scale = (height * s) / th;
        if (limit > 0.f) scale = FMath::Min(scale, (limit * s) / tw);
        const float left = x * s - tw * scale * align;
        const float top = cy * s - th * scale * .5f;
        if (shade) {
            hud.DrawText(text, Tone(0.f, 0.f, 0.f, .80f * color.A), left + .9f * s, top + 1.25f * s, face, scale);
        }
        hud.DrawText(text, color, left, top, face, scale);
    }

    void keycap(const FString& key, float x, float cy, float height = 18.f,
                Tone accent = White, float align = 0.f) const {
        const float textH = FMath::Max(10.f, height * .64f);
        const float tw = measureWidth(key, textH, true);
        const float wBadge = FMath::Max(height, tw + 11.f);
        const float left = x - wBadge * align;
        const float top = cy - height * .5f;
        if (bSlate) {
            NRSlateHUD::AddRoundedBox(left * s, top * s, wBadge * s, height * s, 4.f * s,
                                      KeyBg, Tone(accent.R, accent.G, accent.B, .46f), 1.0f * s);
        } else {
            rrect(left, top, wBadge, height, 4.f, KeyBg, 8);
            rframe(left, top, wBadge, height, 4.f, Tone(accent.R, accent.G, accent.B, .42f), 1.f, 8);
        }
        label(key, left + wBadge * .5f, cy, textH, accent, .5f, 0.f, false, true);
    }

    void pill(const FString& text, float x, float cy, float height, Tone bg, Tone fg,
              float align = 0.f, float padX = 9.f, bool bBold = true) const {
        const float textH = FMath::Max(10.f, height * .58f);
        const float tw = measureWidth(text, textH, bBold);
        const float wPill = tw + padX * 2.f;
        const float left = x - wPill * align;
        rrect(left, cy - height * .5f, wPill, height, height * .5f, bg, 10);
        label(text, left + wPill * .5f, cy, textH, fg, .5f, 0.f, false, bBold);
    }

    // Smooth circle rendered via GPU SDF RoundedBox (full-height radius) under Slate.
    void disk(float x, float y, float r, Tone tone, int32 segs = 0) const {
        if (r <= 0.f || tone.A <= 0.001f) return;
        if (bSlate) {
            NRSlateHUD::AddRoundedBox((x - r) * s, (y - r) * s, (r * 2.f) * s, (r * 2.f) * s, r * s,
                                      tone, FLinearColor::Transparent, 0.f);
            return;
        }
        const int32 n = segs > 0 ? segs : FMath::Clamp(FMath::RoundToInt(r * 1.8f + 16.f), 20, 48);
        TArray<FVector2D> pts;
        pts.Reserve(n);
        const float step = UE_TWO_PI / float(n);
        for (int32 i = 0; i < n; ++i) {
            pts.Emplace(x + r * FMath::Cos(i * step), y + r * FMath::Sin(i * step));
        }
        poly(pts, tone);
    }

    void star(float x, float y, float radius, Tone c) const {
        TArray<FVector2D> pts;
        pts.Reserve(10);
        for (int32 i = 0; i < 10; ++i) {
            const double a = i * PI * .2;
            const double r = radius * (i % 2 ? .44 : 1.);
            pts.Emplace(x + std::sin(a) * r, y - std::cos(a) * r);
        }
        for (int32 i = 0; i < 10; i += 2) {
            poly({pts[(i + 9) % 10], pts[i], pts[i + 1], {x, y}}, c);
        }
    }

    void icon(int id, float x, float y, float size, Tone c) const {
        auto cut = [&](float a, float b, float u, float v, float width = 2.0f) {
            line(x + a * size, y + b * size, x + u * size, y + v * size, c, width * size);
        };
        auto fill = [&](float a, float b, float u, float v) {
            rrect(x + a * size, y + b * size, u * size, v * size, FMath::Max(.5f, size * .8f), c, 6);
        };
        switch (id) {
            case 0: // Radio / Tactical pulse
                for (int side : {-1, 1}) {
                    cut(side * 4, -6, side * 7, 0, 2.2f);
                    cut(side * 7, 0, side * 4, 6, 2.2f);
                    cut(side * 9, -10, side * 13, 0, 1.9f);
                    cut(side * 13, 0, side * 9, 10, 1.9f);
                }
                disk(x, y, 2.8f * size, c, 24);
                break;
            case 1: // Flashlight
                cut(-9, 9, 2, -2, 5.f);
                cut(1, -4, 4, -1, 7.f);
                cut(5, -5, 11, -11, 2.2f);
                cut(8, -2, 14, -4, 2.2f);
                cut(2, -8, 4, -14, 2.2f);
                break;
            case 2: // Outfit
                cut(-12, -6, -4, -10, 2.1f); cut(-4, -10, 0, -6, 2.1f);
                cut(0, -6, 4, -10, 2.1f);   cut(4, -10, 12, -6, 2.1f);
                cut(-12, -6, -13, -1, 2.1f); cut(12, -6, 13, -1, 2.1f);
                cut(-13, -1, -7, 0, 2.1f);   cut(13, -1, 7, 0, 2.1f);
                cut(-7, 0, -7, 10, 2.1f);    cut(7, 0, 7, 10, 2.1f);
                cut(-7, 10, 7, 10, 2.1f);
                break;
            case 3: // Medkit cross
                fill(-3, -10, 6, 20);
                fill(-10, -3, 20, 6);
                break;
            case 4: // Reload / Ammo
                for (int i = 0; i < 3; ++i) fill(-9 + 7 * i, -8, 4.2f, 16);
                cut(-10, 11, 10, 11, 2.2f);
                break;
            case 5: // Hands
                fill(-7, -2, 15, 10);
                fill(-5, 7, 10, 4);
                for (int i = 0; i < 4; ++i) fill(-7 + 4 * i, -9 + (i % 2), 3, 7);
                cut(-10, -3, -6, 4, 3.8f);
                break;
            default:
                break;
        }
    }
};
}
