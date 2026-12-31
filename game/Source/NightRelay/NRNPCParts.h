#pragma once
#include "CoreMinimal.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"

// Compact binary loader for Blender-sculpted modular 3D NPC parts (npc_parts.nrp).
// Stored in Kara's exact normalized rest basis (Right, Forward, Up) relative to Hips_01.
// Zero UserModels cache invalidation; works seamlessly with UNRHumanAnimInstance.
namespace NRNPCParts {

struct FVertex {
    FVector3f Pos;
    FVector3f Norm;
    uint8 B0 = 0, B1 = 0;
    float W0 = 1.f, W1 = 0.f;
};

struct FSubMesh {
    uint8 MatSlot = 0; // 1=hair, 2=skin, 3=main cloth/hat, 4=secondary/skirt/pants, 5=bag/frame, 6=sunglass lens
    TArray<FVertex> Verts;
    TArray<uint16> Indices;
};

struct FPart {
    FString Name;
    uint8 Slot = 0; // 1=hair, 2=beard, 3=hat, 4=glasses, 5=top, 6=bottom, 7=bag
    TArray<FSubMesh> SubMeshes;
};

struct FLibrary {
    bool bLoadedAttempted = false;
    bool bValid = false;
    TArray<FString> BoneNames;
    TArray<FVector> BoneRestRFU;
    TArray<FPart> Parts;
    TMap<FString, int32> PartIndex;

    const FPart* Find(const TCHAR* Name) const {
        if (const int32* Idx = PartIndex.Find(Name)) {
            return Parts.IsValidIndex(*Idx) ? &Parts[*Idx] : nullptr;
        }
        return nullptr;
    }

    static bool ReadBytes(const TArray<uint8>& Buf, int32& Off, void* Out, int32 Count) {
        if (Count < 0 || Off + Count > Buf.Num()) return false;
        FMemory::Memcpy(Out, Buf.GetData() + Off, Count);
        Off += Count;
        return true;
    }

    bool LoadDefault() {
        if (bLoadedAttempted) return bValid;
        bLoadedAttempted = true;
        bValid = false;
        BoneNames.Reset();
        BoneRestRFU.Reset();
        Parts.Reset();
        PartIndex.Reset();

        const FString Candidates[] = {
            FPaths::Combine(FPaths::ProjectContentDir(), TEXT("NightRelayGenerated/NPCParts/npc_parts.nrp")),
            FPaths::Combine(FPaths::ProjectDir(), TEXT("BuildAssets/npc_parts.nrp")),
        };
        TArray<uint8> Buf;
        FString LoadedFrom;
        for (const FString& Path : Candidates) {
            if (FFileHelper::LoadFileToArray(Buf, *Path) && Buf.Num() > 32) {
                LoadedFrom = Path;
                break;
            }
        }
        if (Buf.Num() < 16) {
            UE_LOG(LogTemp, Warning, TEXT("NightRelay NPC parts library not found (npc_parts.nrp)"));
            return false;
        }
        int32 Off = 0;
        uint8 Magic[4] = {};
        uint32 Version = 0, NumBones = 0, NumParts = 0;
        if (!ReadBytes(Buf, Off, Magic, 4) || Magic[0] != 'N' || Magic[1] != 'R' || Magic[2] != 'P' || Magic[3] != '1') return false;
        if (!ReadBytes(Buf, Off, &Version, 4) || Version != 1) return false;
        if (!ReadBytes(Buf, Off, &NumBones, 4) || NumBones == 0 || NumBones > 128) return false;
        if (!ReadBytes(Buf, Off, &NumParts, 4) || NumParts == 0 || NumParts > 256) return false;

        BoneNames.Reserve(NumBones);
        BoneRestRFU.Reserve(NumBones);
        for (uint32 I = 0; I < NumBones; ++I) {
            uint8 Len = 0;
            if (!ReadBytes(Buf, Off, &Len, 1) || Len == 0 || Off + Len > Buf.Num()) return false;
            TArray<char> Str;
            Str.SetNumUninitialized(Len + 1);
            if (!ReadBytes(Buf, Off, Str.GetData(), Len)) return false;
            Str[Len] = 0;
            FString Name = UTF8_TO_TCHAR(Str.GetData());
            // UE Interchange converts ':' in Mixamo bone names to '_'.
            Name.ReplaceInline(TEXT(":"), TEXT("_"));
            float Pos[3] = {};
            if (!ReadBytes(Buf, Off, Pos, 12)) return false;
            BoneNames.Add(MoveTemp(Name));
            BoneRestRFU.Add(FVector(Pos[0], Pos[1], Pos[2]));
        }

        Parts.Reserve(NumParts);
        for (uint32 P = 0; P < NumParts; ++P) {
            uint8 Len = 0, Slot = 0, NumSub = 0;
            if (!ReadBytes(Buf, Off, &Len, 1) || !ReadBytes(Buf, Off, &Slot, 1) || !ReadBytes(Buf, Off, &NumSub, 1)) return false;
            if (Len == 0 || Off + Len > Buf.Num() || NumSub > 16) return false;
            TArray<char> Str;
            Str.SetNumUninitialized(Len + 1);
            if (!ReadBytes(Buf, Off, Str.GetData(), Len)) return false;
            Str[Len] = 0;
            FPart Part;
            Part.Name = UTF8_TO_TCHAR(Str.GetData());
            Part.Slot = Slot;
            Part.SubMeshes.Reserve(NumSub);
            for (uint8 S = 0; S < NumSub; ++S) {
                FSubMesh SM;
                uint32 NV = 0, NI = 0;
                if (!ReadBytes(Buf, Off, &SM.MatSlot, 1) || !ReadBytes(Buf, Off, &NV, 4) || !ReadBytes(Buf, Off, &NI, 4)) return false;
                if (NV > 65535 || NI > 262144) return false;
                SM.Verts.SetNumUninitialized(NV);
                for (uint32 V = 0; V < NV; ++V) {
                    FVertex& Vert = SM.Verts[V];
                    float F[6] = {};
                    if (!ReadBytes(Buf, Off, F, 24)) return false;
                    if (!ReadBytes(Buf, Off, &Vert.B0, 1) || !ReadBytes(Buf, Off, &Vert.B1, 1)) return false;
                    if (!ReadBytes(Buf, Off, &Vert.W0, 4) || !ReadBytes(Buf, Off, &Vert.W1, 4)) return false;
                    Vert.Pos = FVector3f(F[0], F[1], F[2]);
                    Vert.Norm = FVector3f(F[3], F[4], F[5]);
                }
                SM.Indices.SetNumUninitialized(NI);
                if (NI > 0 && !ReadBytes(Buf, Off, SM.Indices.GetData(), NI * sizeof(uint16))) return false;
                Part.SubMeshes.Add(MoveTemp(SM));
            }
            PartIndex.Add(Part.Name, Parts.Num());
            Parts.Add(MoveTemp(Part));
        }

        bValid = true;
        UE_LOG(LogTemp, Display, TEXT("NightRelay NPC parts loaded | parts=%d bones=%d bytes=%d via=%s"),
            Parts.Num(), BoneNames.Num(), Buf.Num(), *LoadedFrom);
        return true;
    }
};

inline FLibrary& GetLibrary() {
    static FLibrary Lib;
    Lib.LoadDefault();
    return Lib;
}

inline FLinearColor SlotColor(uint8 MatSlot, const FLinearColor& Hair, const FLinearColor& Skin,
                              const FLinearColor& MainCloth, const FLinearColor& SecCloth,
                              const FLinearColor& Accessory) {
    switch (MatSlot) {
        case 1: return Hair;
        case 2: return Skin;
        case 3: return MainCloth;
        case 4: return SecCloth;
        case 5: return Accessory;
        case 6: return FLinearColor(0.04f, 0.05f, 0.07f, 1.f); // dark sunglasses lens
        default: return MainCloth;
    }
}

} // namespace NRNPCParts
