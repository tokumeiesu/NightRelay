#include "NRSlateHUD.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/HUD.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"

namespace NRSlateHUD {
namespace {

enum class ECmdType : uint8 {
    Box,
    Preview,
    RoundedBox,
    Line,
    PolyLine,
    Triangles,
    Text,
};

struct FDrawCmd {
    ECmdType Type = ECmdType::Box;
    TSharedPtr<FSlateBrush> Preview;
    float X = 0.f, Y = 0.f, W = 0.f, H = 0.f;
    float Radius = 0.f;
    float Thickness = 1.f;
    float Align = 0.f;
    float Limit = 0.f;
    bool bShade = false;
    bool bBold = false;
    FLinearColor Color = FLinearColor::White;
    FLinearColor Outline = FLinearColor::Transparent;
    FString Text;
    TArray<FVector2f> Points;
    TArray<FVert> Verts;
    TArray<uint32> Indices;
};

struct FFrameData {
    float ClipX = 1280.f;
    float ClipY = 720.f;
    float BlurStrength = 0.f;
    TArray<FDrawCmd> Commands;
    void Reset() {
        Commands.Reset();
    }
};

struct FFontBank {
    bool bInit = false;
    TSharedPtr<FCompositeFont> Regular;
    TSharedPtr<FCompositeFont> Bold;

    void EnsureInit() {
        if (bInit) return;
        bInit = true;

        const FString EngineFonts = FPaths::EngineContentDir() / TEXT("Slate/Fonts");
        const FString RobotoReg = EngineFonts / TEXT("Roboto-Regular.ttf");
        const FString RobotoBold = EngineFonts / TEXT("Roboto-Bold.ttf");
        const FString DroidFallback = EngineFonts / TEXT("DroidSansFallback.ttf");

        // Prefer crisp fixed-weight Japanese system fonts on Windows; fall back to
        // engine-bundled DroidSansFallback so packaged builds always render CJK text.
        FString JPReg;
        FString JPBold;
        const FString WinFonts = TEXT("C:/Windows/Fonts");
        if (IFileManager::Get().FileExists(*(WinFonts / TEXT("YuGothM.ttc")))) {
            JPReg = WinFonts / TEXT("YuGothM.ttc");
        } else if (IFileManager::Get().FileExists(*(WinFonts / TEXT("meiryo.ttc")))) {
            JPReg = WinFonts / TEXT("meiryo.ttc");
        } else {
            JPReg = DroidFallback;
        }

        if (IFileManager::Get().FileExists(*(WinFonts / TEXT("YuGothB.ttc")))) {
            JPBold = WinFonts / TEXT("YuGothB.ttc");
        } else if (IFileManager::Get().FileExists(*(WinFonts / TEXT("meiryob.ttc")))) {
            JPBold = WinFonts / TEXT("meiryob.ttc");
        } else {
            JPBold = JPReg;
        }

        auto Build = [&](const FString& Latin, const FString& CJK, const FName& Name) -> TSharedPtr<FCompositeFont> {
            const FString Primary = IFileManager::Get().FileExists(*Latin) ? Latin : CJK;
            if (!IFileManager::Get().FileExists(*Primary)) {
                return nullptr;
            }
            TSharedPtr<FCompositeFont> Font = MakeShared<FCompositeFont>(
                Name, Primary, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
            if (Primary != CJK && IFileManager::Get().FileExists(*CJK)) {
                Font->FallbackTypeface.Typeface.AppendFont(
                    TEXT("FallbackCJK"), CJK, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
            }
            // Assign Hangul by range. Japanese UI fonts often have CJK
            // ideographs but no syllables for Korean station and shop names.
            const auto AddScript = [&](const FString& Face, std::initializer_list<FIntPoint> Ranges) {
                if (!IFileManager::Get().FileExists(*Face)) return;
                auto& Sub = Font->SubTypefaces.AddDefaulted_GetRef();
                Sub.Typeface.AppendFont(Name, Face, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
                for (const auto& Range : Ranges) Sub.CharacterRanges.Add(FInt32Range(Range.X, Range.Y+1));
            };
            const bool Heavy = Name == FName(TEXT("NRBold"));
            const auto Hangul = WinFonts / TEXT("malgun.ttf");
            const auto HeavyHangul = WinFonts / TEXT("malgunbd.ttf");
            AddScript(Heavy && IFileManager::Get().FileExists(*HeavyHangul) ? HeavyHangul : Hangul,
                      {{0x1100,0x11ff},{0x3130,0x318f},{0xa960,0xa97f},{0xac00,0xd7ff},{0xffa0,0xffdc}});
            AddScript(WinFonts / (Heavy ? TEXT("tahomabd.ttf") : TEXT("tahoma.ttf")),
                      {{0x0590,0x06ff},{0x0750,0x077f},{0x0e00,0x0e7f},{0xfb50,0xfdff},{0xfe70,0xfefc}});
            AddScript(WinFonts / (Heavy ? TEXT("NirmalaB.ttf") : TEXT("Nirmala.ttf")),{{0x0900,0x0dff}});
            return Font;
        };

        Regular = Build(RobotoReg, JPReg, TEXT("NRRegular"));
        Bold = Build(RobotoBold, JPBold, TEXT("NRBold"));
    }

    FSlateFontInfo Make(float PixelHeight, bool bBold) {
        EnsureInit();
        // Quantize to 2pt steps (8..42pt) so Slate font atlases never overflow or thrash VRAM.
        const int32 QuantizedSize = FMath::Clamp(FMath::RoundToInt((PixelHeight * 0.75f) / 2.f) * 2, 8, 42);
        TSharedPtr<FCompositeFont> Chosen = bBold ? (Bold.IsValid() ? Bold : Regular) : Regular;
        if (Chosen.IsValid()) {
            return FSlateFontInfo(Chosen, float(QuantizedSize));
        }
        return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", QuantizedSize);
    }
};

static FFontBank GFonts;

class SNRVectorCanvas final : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SNRVectorCanvas) {}
    SLATE_END_ARGS()

    void Construct(const FArguments&) {
        SetVisibility(EVisibility::HitTestInvisible);
    }

    void Submit(FFrameData&& Data) {
        Frame = MoveTemp(Data);
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    virtual FVector2D ComputeDesiredSize(float) const override {
        return FVector2D::ZeroVector;
    }

    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
                          const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                          int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override {
        const FVector2f LocalSize = FVector2f(AllottedGeometry.GetLocalSize());
        if (Frame.ClipX <= 1.f || Frame.ClipY <= 1.f || LocalSize.X <= 1.f || LocalSize.Y <= 1.f) {
            return LayerId;
        }
        if (Frame.Commands.IsEmpty()) {
            return LayerId;
        }

        const float SX = LocalSize.X / Frame.ClipX;
        const float SY = LocalSize.Y / Frame.ClipY;
        const float SS = FMath::Min(SX, SY);
        const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
        const FSlateRenderTransform RenderTransform = AllottedGeometry.GetAccumulatedRenderTransform();
        FSlateResourceHandle WhiteHandle;
        if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer()) {
            WhiteHandle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*WhiteBrush);
        }

        const auto Snap = [](float V) -> float { return FMath::RoundToFloat(V); };
        const int32 BaseLayer = LayerId;
        BrushPool.Reset();
        BrushPool.Reserve(Frame.Commands.Num());

        for (const FDrawCmd& Cmd : Frame.Commands) {
            switch (Cmd.Type) {
                case ECmdType::Box: {
                    const float X0 = Snap(Cmd.X * SX);
                    const float Y0 = Snap(Cmd.Y * SY);
                    const float X1 = Snap((Cmd.X + Cmd.W) * SX);
                    const float Y1 = Snap((Cmd.Y + Cmd.H) * SY);
                    const float W = FMath::Max(1.f, X1 - X0);
                    const float H = FMath::Max(1.f, Y1 - Y0);
                    FSlateDrawElement::MakeBox(
                        OutDrawElements, BaseLayer,
                        AllottedGeometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X0, Y0))),
                        WhiteBrush, ESlateDrawEffect::None, Cmd.Color);
                    break;
                }
                case ECmdType::Preview: {
                    if(Cmd.Preview&&IsValid(Cmd.Preview->GetResourceObject())){
                        FSlateDrawElement::MakeBox(OutDrawElements,BaseLayer,
                            AllottedGeometry.ToPaintGeometry(FVector2f(Cmd.W*SX,Cmd.H*SY),FSlateLayoutTransform(FVector2f(Cmd.X*SX,Cmd.Y*SY))),
                            Cmd.Preview.Get(),ESlateDrawEffect::IgnoreTextureAlpha,FLinearColor::White);
                    }
                    break;
                }
                case ECmdType::RoundedBox: {
                    const bool bOutlineOnly = (Cmd.Color.A <= 0.001f);
                    // UE 5.8 MakeBox ignores FSlateBrush::TintColor and renders using InTint exclusively.
                    const FLinearColor FillTint = bOutlineOnly ? FLinearColor(0.f, 0.f, 0.f, 0.004f) : Cmd.Color;
                    FSlateRoundedBoxBrush& Brush = BrushPool.Emplace_GetRef(FillTint, FMath::Max(0.f, Cmd.Radius * SS));
                    if (Cmd.Thickness > 0.f && Cmd.Outline.A > 0.001f) {
                        Brush.OutlineSettings = FSlateBrushOutlineSettings(
                            FMath::Max(0.f, Cmd.Radius * SS),
                            FSlateColor(Cmd.Outline),
                            FMath::Max(0.75f, Cmd.Thickness * SS));
                        Brush.OutlineSettings.bUseBrushTransparency = false;
                    }
                    const FVector2f Pos(Cmd.X * SX, Cmd.Y * SY);
                    const FVector2f Size(FMath::Max(0.5f, Cmd.W * SX), FMath::Max(0.5f, Cmd.H * SY));
                    FSlateDrawElement::MakeBox(
                        OutDrawElements, BaseLayer,
                        AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)),
                        &Brush, ESlateDrawEffect::None, FillTint);
                    break;
                }
                case ECmdType::Line: {
                    TArray<FVector2f> Pts;
                    Pts.Reserve(2);
                    Pts.Emplace(Cmd.X * SX, Cmd.Y * SY);
                    Pts.Emplace(Cmd.W * SX, Cmd.H * SY);
                    FSlateDrawElement::MakeLines(
                        OutDrawElements, BaseLayer,
                        AllottedGeometry.ToPaintGeometry(),
                        MoveTemp(Pts), ESlateDrawEffect::None, Cmd.Color, true, FMath::Max(0.75f, Cmd.Thickness * SS));
                    break;
                }
                case ECmdType::PolyLine: {
                    if (Cmd.Points.Num() < 2) break;
                    TArray<FVector2f> Pts;
                    Pts.Reserve(Cmd.Points.Num());
                    for (const FVector2f& P : Cmd.Points) {
                        Pts.Emplace(P.X * SX, P.Y * SY);
                    }
                    FSlateDrawElement::MakeLines(
                        OutDrawElements, BaseLayer,
                        AllottedGeometry.ToPaintGeometry(),
                        MoveTemp(Pts), ESlateDrawEffect::None, Cmd.Color, true, FMath::Max(0.75f, Cmd.Thickness * SS));
                    break;
                }
                case ECmdType::Triangles: {
                    if (!WhiteHandle.IsValid() || Cmd.Verts.IsEmpty() || Cmd.Indices.Num() < 3) break;
                    TArray<FSlateVertex> SlateVerts;
                    SlateVerts.Reserve(Cmd.Verts.Num());
                    for (const FVert& V : Cmd.Verts) {
                        const FVector2f Pos(V.Pos.X * SX, V.Pos.Y * SY);
                        const FColor Col = V.Color.ToFColor(true);
                        SlateVerts.Add(FSlateVertex::Make(RenderTransform, Pos, FVector2f::ZeroVector, Col));
                    }
                    TArray<SlateIndex> Idxs;
                    Idxs.Reserve(Cmd.Indices.Num());
                    for (uint32 I : Cmd.Indices) {
                        Idxs.Add(static_cast<SlateIndex>(I));
                    }
                    FSlateDrawElement::MakeCustomVerts(
                        OutDrawElements, BaseLayer, WhiteHandle, SlateVerts, Idxs, nullptr, 0, 0);
                    break;
                }
                case ECmdType::Text: {
                    if (Cmd.Text.IsEmpty() || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer()) break;
                    FString Display = Cmd.Text;
                    float HeightPx = Cmd.H;
                    FSlateFontInfo FontInfo = GFonts.Make(HeightPx * SY, Cmd.bBold);
                    TSharedRef<FSlateFontMeasure> Measurer = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
                    FVector2D Measured = Measurer->Measure(Display, FontInfo);

                    if (Cmd.Limit > 0.f) {
                        const float LimitLocal = Cmd.Limit * SX;
                        if (Measured.X > LimitLocal) {
                            // Gently shrink down to 78%, then ellipsize to keep Japanese text readable.
                            const float MinRatio = 0.78f;
                            const float FitRatio = LimitLocal / FMath::Max(1.0, Measured.X);
                            if (FitRatio >= MinRatio) {
                                HeightPx *= FitRatio;
                                FontInfo = GFonts.Make(HeightPx * SY, Cmd.bBold);
                                Measured = Measurer->Measure(Display, FontInfo);
                            } else {
                                HeightPx *= MinRatio;
                                FontInfo = GFonts.Make(HeightPx * SY, Cmd.bBold);
                                while (Display.Len() > 1) {
                                    Display.LeftChopInline(1, EAllowShrinking::No);
                                    FString Candidate = Display + TEXT("…");
                                    Measured = Measurer->Measure(Candidate, FontInfo);
                                    if (Measured.X <= LimitLocal) {
                                        Display = MoveTemp(Candidate);
                                        break;
                                    }
                                }
                            }
                        }
                    }

                    const float Left = Cmd.X * SX - float(Measured.X) * Cmd.Align;
                    const float Top = Cmd.Y * SY - float(Measured.Y) * 0.5f;
                    if (Cmd.bShade) {
                        const FLinearColor ShadowColor(0.f, 0.f, 0.f, 0.72f * Cmd.Color.A);
                        FSlateDrawElement::MakeText(
                            OutDrawElements, BaseLayer,
                            AllottedGeometry.ToPaintGeometry(FVector2f(Measured), FSlateLayoutTransform(FVector2f(Left + 1.0f * SX, Top + 1.35f * SY))),
                            Display, FontInfo, ESlateDrawEffect::None, ShadowColor);
                    }
                    FSlateDrawElement::MakeText(
                        OutDrawElements, BaseLayer,
                        AllottedGeometry.ToPaintGeometry(FVector2f(Measured), FSlateLayoutTransform(FVector2f(Left, Top))),
                        Display, FontInfo, ESlateDrawEffect::None, Cmd.Color);
                    break;
                }
                default:
                    break;
            }
        }
        return BaseLayer;
    }

private:
    FFrameData Frame;
    mutable TArray<FSlateRoundedBoxBrush> BrushPool;
};

class SNRCanvasHost final : public SCompoundWidget {
public:
    SLATE_BEGIN_ARGS(SNRCanvasHost) {}
    SLATE_END_ARGS()

    void Construct(const FArguments&) {
        SetVisibility(EVisibility::HitTestInvisible);
        ChildSlot
        [
            SNew(SOverlay)
            + SOverlay::Slot()
            .HAlign(HAlign_Fill)
            .VAlign(VAlign_Fill)
            [
                SAssignNew(BlurWidget, SBackgroundBlur)
                .BlurStrength(0.f)
                .BlurRadius(8)
                .Padding(0.f)
                .Visibility(EVisibility::HitTestInvisible)
            ]
            + SOverlay::Slot()
            .HAlign(HAlign_Fill)
            .VAlign(VAlign_Fill)
            [
                SAssignNew(CanvasWidget, SNRVectorCanvas)
            ]
        ];
    }

    void Present(FFrameData&& Data) {
        const float Strength = FMath::Clamp(Data.BlurStrength, 0.f, 24.f);
        if (BlurWidget.IsValid()) {
            BlurWidget->SetBlurStrength(Strength);
            BlurWidget->SetVisibility(Strength > 0.05f ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
        }
        if (CanvasWidget.IsValid()) {
            CanvasWidget->Submit(MoveTemp(Data));
        }
    }

private:
    TSharedPtr<SBackgroundBlur> BlurWidget;
    TSharedPtr<SNRVectorCanvas> CanvasWidget;
};

static TWeakObjectPtr<AHUD> GOwner;
static TSharedPtr<SNRCanvasHost> GHost;
static FFrameData GPending;
static bool GRecording = false;

} // namespace

bool IsActive() {
    return GRecording && GHost.IsValid();
}

void EnsureAttached(AHUD* Owner) {
    if (!Owner || !GEngine || !GEngine->GameViewport || !FSlateApplication::IsInitialized()) return;
    if (GHost.IsValid() && GOwner.Get() == Owner) return;
    if (GHost.IsValid()) {
        GEngine->GameViewport->RemoveViewportWidgetContent(GHost.ToSharedRef());
        GHost.Reset();
    }
    SAssignNew(GHost, SNRCanvasHost);
    GOwner = Owner;
    GEngine->GameViewport->AddViewportWidgetContent(GHost.ToSharedRef(), 50);
}

void Detach(AHUD* Owner) {
    if (Owner && GOwner.IsValid() && GOwner.Get() != Owner) return;
    GRecording = false;
    GPending.Reset();
    if (GHost.IsValid() && GEngine && GEngine->GameViewport) {
        GEngine->GameViewport->RemoveViewportWidgetContent(GHost.ToSharedRef());
    }
    GHost.Reset();
    GOwner.Reset();
}

bool BeginFrame(AHUD* Owner, float ClipX, float ClipY, float BlurStrength) {
    EnsureAttached(Owner);
    if (!GHost.IsValid()) {
        GRecording = false;
        return false;
    }
    GPending.Reset();
    GPending.ClipX = ClipX;
    GPending.ClipY = ClipY;
    GPending.BlurStrength = BlurStrength;
    GRecording = true;
    return true;
}

void EndFrame() {
    if (!GRecording) return;
    GRecording = false;
    if (GHost.IsValid()) {
        GHost->Present(MoveTemp(GPending));
    }
    GPending.Reset();
}

void SetBlur(float BlurStrength) {
    if (GRecording) {
        GPending.BlurStrength = FMath::Max(GPending.BlurStrength, BlurStrength);
    }
}

FSlateFontInfo GetFont(float PixelHeight, bool bBold) {
    return GFonts.Make(PixelHeight, bBold);
}

float MeasureWidth(const FString& Text, float PixelHeight, bool bBold) {
    if (Text.IsEmpty() || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer()) {
        return 0.f;
    }
    const FSlateFontInfo Info = GFonts.Make(PixelHeight, bBold);
    return float(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Info).X);
}

void AddPreview(UObject* Image,float X,float Y,float W,float H){
    if(!GRecording||!Image)return;
    FDrawCmd Cmd;Cmd.Type=ECmdType::Preview;Cmd.X=X;Cmd.Y=Y;Cmd.W=W;Cmd.H=H;
    Cmd.Preview=MakeShared<FSlateBrush>();Cmd.Preview->SetResourceObject(Image);
    Cmd.Preview->DrawAs=ESlateBrushDrawType::Image;
    GPending.Commands.Add(MoveTemp(Cmd));
}
void AddBox(float X, float Y, float W, float H, const FLinearColor& Color) {
    if (!GRecording || W <= 0.f || H <= 0.f || Color.A <= 0.001f) return;
    FDrawCmd Cmd;
    Cmd.Type = ECmdType::Box;
    Cmd.X = X; Cmd.Y = Y; Cmd.W = W; Cmd.H = H; Cmd.Color = Color;
    GPending.Commands.Add(MoveTemp(Cmd));
}

void AddRoundedBox(float X, float Y, float W, float H, float Radius,
                   const FLinearColor& Fill, const FLinearColor& OutlineColor, float OutlineWidth) {
    if (!GRecording || W <= 0.f || H <= 0.f) return;
    if (Fill.A <= 0.001f && (OutlineColor.A <= 0.001f || OutlineWidth <= 0.f)) return;
    FDrawCmd Cmd;
    Cmd.Type = ECmdType::RoundedBox;
    Cmd.X = X; Cmd.Y = Y; Cmd.W = W; Cmd.H = H;
    Cmd.Radius = Radius;
    Cmd.Color = Fill;
    Cmd.Outline = OutlineColor;
    Cmd.Thickness = OutlineWidth;
    GPending.Commands.Add(MoveTemp(Cmd));
}

void AddLine(float X0, float Y0, float X1, float Y1, const FLinearColor& Color, float Thickness) {
    if (!GRecording || Color.A <= 0.001f) return;
    FDrawCmd Cmd;
    Cmd.Type = ECmdType::Line;
    Cmd.X = X0; Cmd.Y = Y0; Cmd.W = X1; Cmd.H = Y1;
    Cmd.Color = Color; Cmd.Thickness = Thickness;
    GPending.Commands.Add(MoveTemp(Cmd));
}

void AddPolyLine(const TArray<FVector2f>& Points, const FLinearColor& Color, float Thickness) {
    if (!GRecording || Points.Num() < 2 || Color.A <= 0.001f) return;
    FDrawCmd Cmd;
    Cmd.Type = ECmdType::PolyLine;
    Cmd.Points = Points;
    Cmd.Color = Color;
    Cmd.Thickness = Thickness;
    GPending.Commands.Add(MoveTemp(Cmd));
}

void AddTriangles(const TArray<FVert>& Verts, const TArray<uint32>& Indices) {
    if (!GRecording || Verts.IsEmpty() || Indices.Num() < 3) return;
    FDrawCmd Cmd;
    Cmd.Type = ECmdType::Triangles;
    Cmd.Verts = Verts;
    Cmd.Indices = Indices;
    GPending.Commands.Add(MoveTemp(Cmd));
}

void AddText(const FString& Text, float X, float CY, float PixelHeight,
             const FLinearColor& Color, float Align, float LimitPx, bool bShade, bool bBold) {
    if (!GRecording || Text.IsEmpty() || Color.A <= 0.001f) return;
    FDrawCmd Cmd;
    Cmd.Type = ECmdType::Text;
    Cmd.Text = Text;
    Cmd.X = X; Cmd.Y = CY; Cmd.H = PixelHeight;
    Cmd.Color = Color; Cmd.Align = Align; Cmd.Limit = LimitPx;
    Cmd.bShade = bShade; Cmd.bBold = bBold;
    GPending.Commands.Add(MoveTemp(Cmd));
}

} // namespace NRSlateHUD
