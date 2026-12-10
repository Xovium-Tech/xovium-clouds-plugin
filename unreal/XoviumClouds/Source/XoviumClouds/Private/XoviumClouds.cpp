#include "Components/VolumetricCloudComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformMisc.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "String/LexFromString.h"
#include "Modules/ModuleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

class FXoviumCloudsModule final : public IModuleInterface
{
    FDelegateHandle Handle;
    FDelegateHandle Cleanup;
    TWeakObjectPtr<UWorld> Active;

    void ResetSampling()
    {
        IConsoleManager::Get().UnsetAllConsoleVariablesWithTag(TEXT("XoviumClouds"), ECVF_SetByPluginLowPriority);
        Active.Reset();
    }

    void RemoveLayer(UWorld* World, bool, bool)
    {
        if (World == Active.Get()) ResetSampling();
    }

    static float Metres(const TCHAR* Key, float Default)
    {
        float Result;
        const FString Value = FPlatformMisc::GetEnvironmentVariable(Key);
        if (!LexTryParseString(Result, *Value) || !FMath::IsFinite(Result) || Result <= 0.f)
            return Default;
        return Result;
    }

    void AddLayer(const FActorsInitializedParams& Params)
    {
        UWorld* World = Params.World;
        if (!World || !World->IsGameWorld() || !FApp::CanEverRender() || World->IsNetMode(NM_DedicatedServer))
            return;
        for (TActorIterator<AVolumetricCloud> It(World); It; ++It)
            return; // Keep map-authored weather.

        FActorSpawnParameters Spawn;
        Spawn.ObjectFlags |= RF_Transient;
        AVolumetricCloud* Actor = World->SpawnActor<AVolumetricCloud>(Spawn);
        if (!Actor) return;
        auto* Cloud = Actor->FindComponentByClass<UVolumetricCloudComponent>();
        if (!Cloud) return;
        const bool Lite = FPlatformMisc::GetEnvironmentVariable(TEXT("XOVIUM_CLOUD_QUALITY")) == TEXT("lite");
        Cloud->SetLayerBottomAltitude(Metres(TEXT("XOVIUM_CLOUD_BASE"), 320.f) * .001f);
        Cloud->SetLayerHeight(Metres(TEXT("XOVIUM_CLOUD_HEIGHT"), 360.f) * .001f);
        Cloud->SetViewSampleCountScale(Lite ? .1875f : .3333f);
        Cloud->SetShadowViewSampleCountScale(.25f);
        Cloud->SetShadowTracingDistance(1.2f);
        Cloud->SetReflectionViewSampleCountScale(.125f);
        Cloud->SetShadowReflectionViewSampleCountScale(.125f);
        Cloud->SetTracingStartMaxDistance(20.f);
        Cloud->SetTracingMaxDistance(12.f);
        Cloud->SetStopTracingTransmittanceThreshold(.035f);
        Cloud->SetbUsePerSampleAtmosphericLightTransmittance(false);
        if (auto* Parent = Cloud->GetMaterial())
        {
            // The engine material defaults to a 256 km pattern and a 10 km
            // layer. Scale it for local flight and preserve optical depth.
            auto* Weather = UMaterialInstanceDynamic::Create(Parent, Cloud);
            const float Height = FMath::Max(Cloud->LayerHeight, 0.02f);
            Weather->SetScalarParameterValue(TEXT("Layout_CloudGlobalScale"), FMath::Clamp(32.f*Height, 7.f, 128.f));
            Weather->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), 0.045f);
            Weather->SetScalarParameterValue(TEXT("Cloud_GlobalDensity"), FMath::Clamp(0.023f/Height, 0.008f, 0.3f));
            Cloud->SetMaterial(Weather);
            // Distribute the existing ray budget over the low layer. The
            // engine default of 15 km gives only two samples near the plane.
            if (auto* Distance = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud.DistanceToSampleMaxCount")))
            {
                Active = World;
                Distance->Set(Height, ECVF_SetByPluginLowPriority, TEXT("XoviumClouds"));
            }
        }
        UE_LOG(LogTemp, Display, TEXT("[XoviumClouds] Volumetric cloud layer registered"));
    }

public:
    void StartupModule() override
    {
        if (FPlatformMisc::GetEnvironmentVariable(TEXT("XOVIUM_CLOUDS")) == TEXT("1"))
        {
            Handle = FWorldDelegates::OnWorldInitializedActors.AddRaw(this, &FXoviumCloudsModule::AddLayer);
            Cleanup = FWorldDelegates::OnWorldCleanup.AddRaw(this, &FXoviumCloudsModule::RemoveLayer);
        }
    }
    void ShutdownModule() override
    {
        FWorldDelegates::OnWorldInitializedActors.Remove(Handle);
        FWorldDelegates::OnWorldCleanup.Remove(Cleanup);
        if (Handle.IsValid()) ResetSampling();
    }
};
IMPLEMENT_MODULE(FXoviumCloudsModule, XoviumClouds)
