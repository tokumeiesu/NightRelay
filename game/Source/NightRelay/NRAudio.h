#pragma once

#include "CoreMinimal.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"

// Lightweight asset-free procedural audio helpers matching NRFirearms.inl's
// USoundWaveProcedural approach so audio works in every build without imported assets.
namespace NRAudio {
inline float& MasterVolumeRef() {
    static float Volume = 0.8f;
    return Volume;
}
inline void SetMasterVolume(float Value) {
    MasterVolumeRef() = FMath::Clamp(Value, 0.f, 1.f);
}
inline float MasterVolume() {
    return MasterVolumeRef();
}

inline void EmitPCM(UObject* Context, UWorld* World, const FVector& Location,
                    const TArray<int16>& PCM, int32 SampleRate, float Gain,
                    float Pitch = 1.f, bool b2D = false) {
    if (!Context || !World || PCM.IsEmpty() || SampleRate <= 0) return;
    const float Vol = FMath::Clamp(Gain * MasterVolume(), 0.f, 1.5f);
    if (Vol <= 0.001f) return;
    auto* Sound = NewObject<USoundWaveProcedural>();
    if (!Sound) return;
    const float Life = float(PCM.Num()) / float(SampleRate);
    Sound->NumChannels = 1;
    Sound->SetSampleRate(SampleRate);
    Sound->Duration = Life;
    Sound->QueueAudio(reinterpret_cast<const uint8*>(PCM.GetData()), PCM.Num() * sizeof(int16));
    UAudioComponent* Audio = b2D
        ? UGameplayStatics::SpawnSound2D(Context, Sound, Vol, Pitch)
        : UGameplayStatics::SpawnSoundAtLocation(Context, Sound, Location, FRotator::ZeroRotator, Vol, Pitch);
    if (Audio) Audio->StopDelayed(Life + 0.08f);
}

// Kind: 0=move/tick, 1=confirm, 2=back/cancel, 3=purchase/success, 4=error/deny
inline void PlayUI(UObject* Context, UWorld* World, int32 Kind) {
    constexpr int32 Rate = 24000;
    const double Life = Kind == 3 ? 0.24 : (Kind == 4 ? 0.19 : 0.10);
    TArray<int16> PCM;
    PCM.SetNumUninitialized(FMath::Max(1, int32(Life * Rate)));
    for (int32 I = 0; I < PCM.Num(); ++I) {
        const double T = double(I) / Rate;
        double V = 0.0;
        if (Kind == 0) {
            V = 0.22 * FMath::Sin(2.0 * PI * 680.0 * T) * FMath::Exp(-T * 52.0);
        } else if (Kind == 1) {
            const double Freq = T < 0.045 ? 523.25 : 783.99;
            V = 0.30 * FMath::Sin(2.0 * PI * Freq * T) * FMath::Exp(-T * 26.0);
        } else if (Kind == 2) {
            const double Freq = T < 0.045 ? 440.0 : 329.63;
            V = 0.24 * FMath::Sin(2.0 * PI * Freq * T) * FMath::Exp(-T * 28.0);
        } else if (Kind == 3) {
            const double Freq = T < 0.08 ? 659.25 : 987.77;
            V = 0.32 * FMath::Sin(2.0 * PI * Freq * T) * FMath::Exp(-FMath::Max(0.0, T - (T < 0.08 ? 0.0 : 0.08)) * 18.0);
        } else {
            V = 0.28 * FMath::Sin(2.0 * PI * 190.0 * T) * FMath::Exp(-T * 22.0);
        }
        PCM[I] = int16(26000.0 * FMath::Clamp(V, -1.0, 1.0) * FMath::Min(1.0, (Life - T) * 60.0));
    }
    EmitPCM(Context, World, FVector::ZeroVector, PCM, Rate, 0.45f, 1.f, true);
}

// Surface: 0=asphalt/concrete, 1=grass/dirt, 2=water, 3=interior wood/tile
inline void PlayFootstep(UObject* Context, UWorld* World, const FVector& Location, int32 Surface) {
    constexpr int32 Rate = 24000;
    const double Life = Surface == 2 ? 0.16 : 0.085;
    TArray<int16> PCM;
    PCM.SetNumUninitialized(int32(Life * Rate));
    FRandomStream Noise(FMath::Rand());
    double Filtered = 0.0;
    const double Cutoff = Surface == 2 ? 0.18 : (Surface == 1 ? 0.10 : (Surface == 3 ? 0.34 : 0.22));
    for (int32 I = 0; I < PCM.Num(); ++I) {
        const double T = double(I) / Rate;
        const double N = Noise.FRand() * 2.0 - 1.0;
        Filtered += Cutoff * (N - Filtered);
        const double Thump = (Surface == 3 ? 0.35 : 0.22) * FMath::Sin(2.0 * PI * (Surface == 3 ? 135.0 : 88.0) * T) * FMath::Exp(-T * 58.0);
        const double Body = Filtered * FMath::Exp(-T * (Surface == 2 ? 20.0 : 42.0));
        PCM[I] = int16(18000.0 * FMath::Clamp(Thump + Body, -1.0, 1.0) * FMath::Min(1.0, (Life - T) * 70.0));
    }
    EmitPCM(Context, World, Location, PCM, Rate, Surface == 2 ? 0.36f : 0.22f, FMath::FRandRange(0.92f, 1.08f), false);
}

// Two-tone convenience store automatic door chime.
inline void PlayDoorChime(UObject* Context, UWorld* World, const FVector& Location) {
    constexpr int32 Rate = 24000;
    constexpr double Life = 0.62;
    TArray<int16> PCM;
    PCM.SetNumUninitialized(int32(Life * Rate));
    for (int32 I = 0; I < PCM.Num(); ++I) {
        const double T = double(I) / Rate;
        double V = 0.0;
        if (T < 0.28) {
            V = 0.35 * FMath::Sin(2.0 * PI * 659.25 * T) * FMath::Exp(-T * 7.5);
        } else {
            const double U = T - 0.28;
            V = 0.35 * FMath::Sin(2.0 * PI * 523.25 * U) * FMath::Exp(-U * 6.5);
        }
        PCM[I] = int16(24000.0 * FMath::Clamp(V, -1.0, 1.0) * FMath::Min(1.0, (Life - T) * 35.0));
    }
    EmitPCM(Context, World, Location, PCM, Rate, 0.38f, 1.f, false);
}

// Kind: 0=squelch/static burst, 1=chapter tune-in jingle, 2=cassette click
inline void PlayRadioCue(UObject* Context, UWorld* World, const FVector& Location, int32 Kind) {
    constexpr int32 Rate = 24000;
    const double Life = Kind == 1 ? 0.72 : (Kind == 0 ? 0.26 : 0.09);
    TArray<int16> PCM;
    PCM.SetNumUninitialized(int32(Life * Rate));
    FRandomStream Noise(FMath::Rand());
    double Band = 0.0;
    for (int32 I = 0; I < PCM.Num(); ++I) {
        const double T = double(I) / Rate;
        const double N = Noise.FRand() * 2.0 - 1.0;
        Band += 0.25 * (N - Band);
        double V = 0.0;
        if (Kind == 0) {
            V = 0.45 * Band * (0.4 + 0.6 * FMath::Sin(2.0 * PI * 14.0 * T));
            V += 0.16 * FMath::Sin(2.0 * PI * 1420.0 * T) * FMath::Exp(-T * 20.0);
        } else if (Kind == 1) {
            const double ToneA = T < 0.22 ? FMath::Sin(2.0 * PI * 440.0 * T) * FMath::Exp(-T * 5.0) : 0.0;
            const double U = FMath::Max(0.0, T - 0.18);
            const double ToneB = T >= 0.18 ? FMath::Sin(2.0 * PI * 554.37 * U) * FMath::Exp(-U * 4.5) : 0.0;
            const double ToneC = T >= 0.34 ? FMath::Sin(2.0 * PI * 659.25 * (T - 0.34)) * FMath::Exp(-(T - 0.34) * 3.8) : 0.0;
            V = 0.28 * (ToneA + ToneB + ToneC) + 0.12 * Band * FMath::Exp(-T * 3.0);
        } else {
            V = 0.48 * N * FMath::Exp(-T * 110.0) + 0.22 * FMath::Sin(2.0 * PI * 310.0 * T) * FMath::Exp(-T * 45.0);
        }
        PCM[I] = int16(24000.0 * FMath::Clamp(V, -1.0, 1.0) * FMath::Min(1.0, (Life - T) * 50.0));
    }
    EmitPCM(Context, World, Location, PCM, Rate, 0.48f, 1.f, true);
}

// Short speed-modulated engine hum grain (trigger periodically while driving).
inline void PlayEnginePulse(UObject* Context, UWorld* World, const FVector& Location, float SpeedRatio) {
    constexpr int32 Rate = 24000;
    constexpr double Life = 0.18;
    TArray<int16> PCM;
    PCM.SetNumUninitialized(int32(Life * Rate));
    const double Clamped = FMath::Clamp(double(SpeedRatio), 0.0, 1.0);
    const double BaseFreq = 48.0 + Clamped * 112.0;
    for (int32 I = 0; I < PCM.Num(); ++I) {
        const double T = double(I) / Rate;
        const double Env = FMath::Sin(PI * FMath::Clamp(T / Life, 0.0, 1.0));
        const double Saw = 0.55 * FMath::Sin(2.0 * PI * BaseFreq * T)
                         + 0.28 * FMath::Sin(4.0 * PI * BaseFreq * T)
                         + 0.12 * FMath::Sin(6.0 * PI * BaseFreq * T);
        PCM[I] = int16(18000.0 * FMath::Clamp(Saw * Env, -1.0, 1.0));
    }
    EmitPCM(Context, World, Location, PCM, Rate, 0.16f + 0.14f * float(Clamped), 1.f, false);
}

// Heavy car door latch open / damped thud close.
inline void PlayDoorClunk(UObject* Context, UWorld* World, const FVector& Location, bool bOpen) {
    constexpr int32 Rate = 24000;
    const double Life = bOpen ? 0.16 : 0.24;
    TArray<int16> PCM;
    PCM.SetNumUninitialized(int32(Life * Rate));
    FRandomStream Noise(FMath::Rand());
    double Low = 0.0;
    for (int32 I = 0; I < PCM.Num(); ++I) {
        const double T = double(I) / Rate;
        const double N = Noise.FRand() * 2.0 - 1.0;
        Low += 0.09 * (N - Low);
        double V = 0.0;
        if (bOpen) {
            V = 0.55 * N * FMath::Exp(-T * 85.0) + 0.35 * FMath::Sin(2.0 * PI * 640.0 * T) * FMath::Exp(-T * 45.0);
        } else {
            V = 1.4 * Low * FMath::Exp(-T * 18.0) + 0.72 * FMath::Sin(2.0 * PI * 68.0 * T) * FMath::Exp(-T * 26.0)
              + 0.28 * N * FMath::Exp(-T * 110.0);
        }
        PCM[I] = int16(26000.0 * FMath::Clamp(V, -1.0, 1.0) * FMath::Min(1.0, (Life - T) * 55.0));
    }
    EmitPCM(Context, World, Location, PCM, Rate, bOpen ? 0.42f : 0.68f, 1.f, false);
}

// Windshield wiper rubber sweep sound.
inline void PlayWiperSweep(UObject* Context, UWorld* World, const FVector& Location) {
    constexpr int32 Rate = 24000;
    constexpr double Life = 0.30;
    TArray<int16> PCM;
    PCM.SetNumUninitialized(int32(Life * Rate));
    FRandomStream Noise(FMath::Rand());
    double Band = 0.0;
    for (int32 I = 0; I < PCM.Num(); ++I) {
        const double T = double(I) / Rate;
        const double Env = FMath::Sin(PI * FMath::Clamp(T / Life, 0.0, 1.0));
        const double N = Noise.FRand() * 2.0 - 1.0;
        Band += 0.16 * (N - Band);
        PCM[I] = int16(14000.0 * FMath::Clamp(Band * 1.4 * Env, -1.0, 1.0));
    }
    EmitPCM(Context, World, Location, PCM, Rate, 0.26f, FMath::FRandRange(0.95f, 1.05f), true);
}

// Realistic dual-tone car horn (410 Hz + 510 Hz).
inline void PlayHorn(UObject* Context, UWorld* World, const FVector& Location) {
    constexpr int32 Rate = 24000;
    constexpr double Life = 0.38;
    TArray<int16> PCM;
    PCM.SetNumUninitialized(int32(Life * Rate));
    for (int32 I = 0; I < PCM.Num(); ++I) {
        const double T = double(I) / Rate;
        const double Attack = FMath::Min(1.0, T * 55.0);
        const double Release = FMath::Min(1.0, (Life - T) * 35.0);
        const double A = FMath::Sin(2.0 * PI * 410.0 * T) + 0.35 * FMath::Sin(4.0 * PI * 410.0 * T);
        const double B = FMath::Sin(2.0 * PI * 510.0 * T) + 0.35 * FMath::Sin(4.0 * PI * 510.0 * T);
        PCM[I] = int16(18000.0 * FMath::Clamp((A + B) * 0.42 * Attack * Release, -1.0, 1.0));
    }
    EmitPCM(Context, World, Location, PCM, Rate, 0.62f, 1.f, false);
}

// Resonant filtered tire screech during hard cornering / handbrake drift.
inline void PlayTireSkid(UObject* Context, UWorld* World, const FVector& Location, float Intensity) {
    constexpr int32 Rate = 24000;
    constexpr double Life = 0.22;
    TArray<int16> PCM;
    PCM.SetNumUninitialized(int32(Life * Rate));
    FRandomStream Noise(FMath::Rand());
    const double Amp = FMath::Clamp(double(Intensity), 0.15, 1.0);
    double Band = 0.0;
    for (int32 I = 0; I < PCM.Num(); ++I) {
        const double T = double(I) / Rate;
        const double Env = FMath::Sin(PI * FMath::Clamp(T / Life, 0.0, 1.0));
        const double N = Noise.FRand() * 2.0 - 1.0;
        Band += 0.30 * (N - Band);
        const double Screech = FMath::Sin(2.0 * PI * (1520.0 + 180.0 * FMath::Sin(2.0 * PI * 9.0 * T)) * T);
        const double Harm = 0.4 * FMath::Sin(2.0 * PI * 2280.0 * T);
        PCM[I] = int16(16000.0 * FMath::Clamp((Screech * 0.52 + Harm * 0.25 + Band * 0.45) * Env * Amp, -1.0, 1.0));
    }
    EmitPCM(Context, World, Location, PCM, Rate, 0.38f * float(Amp), FMath::FRandRange(0.96f, 1.05f), false);
}

// Spatialized alternating police wail / hi-lo siren burst.
inline void PlayPoliceSiren(UObject* Context, UWorld* World, const FVector& Location, int32 Phase) {
    constexpr int32 Rate = 24000;
    constexpr double Life = 0.92;
    TArray<int16> PCM;
    PCM.SetNumUninitialized(int32(Life * Rate));
    double AccPhase = 0.0;
    for (int32 I = 0; I < PCM.Num(); ++I) {
        const double T = double(I) / Rate;
        const double Env = FMath::Min(1.0, T * 20.0) * FMath::Min(1.0, (Life - T) * 20.0);
        const double Sweep = (Phase % 2 == 0)
            ? (660.0 + 480.0 * FMath::Sin(PI * T / Life))
            : (T < Life * 0.5 ? 770.0 : 960.0);
        AccPhase += 2.0 * PI * Sweep / double(Rate);
        const double Sig = 0.72 * FMath::Sin(AccPhase) + 0.22 * FMath::Sin(2.0 * AccPhase);
        PCM[I] = int16(17500.0 * FMath::Clamp(Sig * Env, -1.0, 1.0));
    }
    EmitPCM(Context, World, Location, PCM, Rate, 0.56f, 1.f, false);
}

// Lightweight 4-station procedural car radio (0=OFF, 1=NIGHTWAVE FM, 2=TOKYO LO-FI, 3=HIGHWAY PULSE, 4=CITY WEATHER)
inline int32& RadioStationRef() {
    static int32 Station = 0;
    return Station;
}
inline int32 RadioStation() { return RadioStationRef(); }
inline const TCHAR* RadioStationName(int32 Station = -1) {
    const int32 S = (Station < 0) ? RadioStationRef() : Station;
    switch (S % 5) {
        case 1: return TEXT("NIGHTWAVE FM");
        case 2: return TEXT("TOKYO LO-FI");
        case 3: return TEXT("HIGHWAY PULSE");
        case 4: return TEXT("WEATHER & NEWS");
        default: return TEXT("RADIO OFF");
    }
}
inline int32 CycleRadio(UObject* Context, UWorld* World) {
    RadioStationRef() = (RadioStationRef() + 1) % 5;
    PlayRadioCue(Context, World, FVector::ZeroVector, RadioStationRef() == 0 ? 2 : 0);
    return RadioStationRef();
}
inline void TickRadio(UObject* Context, UWorld* World, double Now) {
    static double NextBeatAt = 0.0;
    static int32 Bar = 0;
    const int32 S = RadioStationRef();
    if (S == 0 || !Context || !World || Now < NextBeatAt) return;
    constexpr int32 Rate = 22050;
    constexpr double Life = 1.60;
    NextBeatAt = Now + 1.56;
    TArray<int16> PCM;
    PCM.SetNumUninitialized(int32(Life * Rate));
    FRandomStream Noise(Bar * 1337 + S * 17);
    double Hiss = 0.0;
    const int32 Prog = Bar % 4;
    ++Bar;
    if (S == 1) {
        // Synthwave bass arpeggio
        static const double Roots[4] = {110.0, 87.31, 98.0, 130.81};
        const double Root = Roots[Prog];
        for (int32 I = 0; I < PCM.Num(); ++I) {
            const double T = double(I) / Rate;
            const int32 Step = int32(T * 5.0) % 4;
            const double Mult = Step == 0 ? 1.0 : Step == 1 ? 1.5 : Step == 2 ? 2.0 : 1.5;
            const double LocalT = FMath::Fmod(T, 0.20);
            const double Env = FMath::Exp(-LocalT * 6.5);
            const double Bass = 0.50 * FMath::Sin(2.0 * PI * Root * Mult * T) + 0.22 * FMath::Sin(4.0 * PI * Root * Mult * T);
            const double Pad = 0.14 * (FMath::Sin(2.0 * PI * Root * 2.0 * T) + FMath::Sin(2.0 * PI * Root * 2.99 * T));
            const double Fade = FMath::Min(1.0, T * 20.0) * FMath::Min(1.0, (Life - T) * 20.0);
            PCM[I] = int16(9000.0 * FMath::Clamp((Bass * Env + Pad) * Fade, -1.0, 1.0));
        }
    } else if (S == 2) {
        // Warm Tokyo Lo-Fi chords + gentle vinyl crackle
        static const double Chords[4][3] = {{261.63,329.63,392.0},{220.0,261.63,329.63},{174.61,220.0,261.63},{196.0,246.94,293.66}};
        for (int32 I = 0; I < PCM.Num(); ++I) {
            const double T = double(I) / Rate;
            const double Fade = FMath::Sin(PI * FMath::Clamp(T / Life, 0.0, 1.0));
            const double Chord = (FMath::Sin(2.0*PI*Chords[Prog][0]*T) + FMath::Sin(2.0*PI*Chords[Prog][1]*T) + FMath::Sin(2.0*PI*Chords[Prog][2]*T)) * 0.24;
            const double N = Noise.FRand() * 2.0 - 1.0;
            Hiss += 0.06 * (N - Hiss);
            PCM[I] = int16(8200.0 * FMath::Clamp(Chord * Fade + Hiss * 0.20, -1.0, 1.0));
        }
    } else if (S == 3) {
        // Driving highway pulse
        static const double Roots[4] = {82.41, 82.41, 98.0, 110.0};
        const double Root = Roots[Prog];
        for (int32 I = 0; I < PCM.Num(); ++I) {
            const double T = double(I) / Rate;
            const double Beat = FMath::Fmod(T, 0.40);
            const double Kick = FMath::Sin(2.0 * PI * (120.0 - 70.0 * FMath::Min(1.0, Beat * 8.0)) * Beat) * FMath::Exp(-Beat * 14.0);
            const double Sub = 0.42 * FMath::Sin(2.0 * PI * Root * T) * (0.55 + 0.45 * FMath::Sin(2.0 * PI * 5.0 * T));
            const double Fade = FMath::Min(1.0, T * 24.0) * FMath::Min(1.0, (Life - T) * 24.0);
            PCM[I] = int16(10500.0 * FMath::Clamp((Kick * 0.55 + Sub) * Fade, -1.0, 1.0));
        }
    } else {
        // Calm ambient city rain & soft chime
        for (int32 I = 0; I < PCM.Num(); ++I) {
            const double T = double(I) / Rate;
            const double N = Noise.FRand() * 2.0 - 1.0;
            Hiss += 0.14 * (N - Hiss);
            const double Chime = (Prog == 0 && T < 0.8) ? 0.22 * FMath::Sin(2.0 * PI * 523.25 * T) * FMath::Exp(-T * 4.0) : 0.0;
            const double Fade = FMath::Min(1.0, T * 18.0) * FMath::Min(1.0, (Life - T) * 18.0);
            PCM[I] = int16(7500.0 * FMath::Clamp((Hiss * 0.55 + Chime) * Fade, -1.0, 1.0));
        }
    }
    EmitPCM(Context, World, FVector::ZeroVector, PCM, Rate, 0.26f, 1.f, true);
}
}
