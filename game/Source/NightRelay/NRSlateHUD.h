#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"

class AHUD;

// Pure C++ Slate UI renderer for Night Relay.
// Renders all NRDash::Paint primitives via GPU SDF rounded boxes, antialiased lines,
// batched gradient triangles, FreeType vector fonts, and real SBackgroundBlur.
namespace NRSlateHUD {

struct FVert {
    FVector2f Pos;
    FLinearColor Color;
};

// Returns true when the Slate overlay is active and ready for the current frame.
bool IsActive();

// Lifecycle bound to ANRHUD.
void EnsureAttached(AHUD* Owner);
void Detach(AHUD* Owner);

// Frame capture API called from ANRHUD::DrawHUD() via RAII FFrameScope.
// ClipX/ClipY are the canvas pixel dimensions used by NRDash::Layout.
bool BeginFrame(AHUD* Owner, float ClipX, float ClipY, float BlurStrength = 0.f);
void EndFrame();
void SetBlur(float BlurStrength);

// Font utilities using FreeType-backed composite fonts (Roboto + Yu Gothic / DroidSansFallback).
FSlateFontInfo GetFont(float PixelHeight, bool bBold);
float MeasureWidth(const FString& Text, float PixelHeight, bool bBold);

// Vector / SDF drawing commands (all coordinates in canvas pixel space).
void AddPreview(UObject* Image,float X,float Y,float W,float H);
void AddBox(float X, float Y, float W, float H, const FLinearColor& Color);
void AddRoundedBox(float X, float Y, float W, float H, float Radius,
                   const FLinearColor& Fill, const FLinearColor& OutlineColor, float OutlineWidth);
void AddLine(float X0, float Y0, float X1, float Y1, const FLinearColor& Color, float Thickness);
void AddPolyLine(const TArray<FVector2f>& Points, const FLinearColor& Color, float Thickness);
void AddTriangles(const TArray<FVert>& Verts, const TArray<uint32>& Indices);
void AddText(const FString& Text, float X, float CY, float PixelHeight,
             const FLinearColor& Color, float Align, float LimitPx, bool bShade, bool bBold);

struct FFrameScope {
    bool bRecording = false;
    FFrameScope(AHUD* Owner, float ClipX, float ClipY, float BlurStrength = 0.f) {
        bRecording = BeginFrame(Owner, ClipX, ClipY, BlurStrength);
    }
    ~FFrameScope() {
        if (bRecording) EndFrame();
    }
    FFrameScope(const FFrameScope&) = delete;
    FFrameScope& operator=(const FFrameScope&) = delete;
};

} // namespace NRSlateHUD
